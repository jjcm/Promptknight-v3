package main

import (
	"context"
	"encoding/json"
	"errors"
	"io"
	"net/http"
	"net/url"
	"strings"
	"time"

	stripe "github.com/stripe/stripe-go/v84"
	"github.com/stripe/stripe-go/v84/webhook"
)

// Both the site and the app link to the same one-time USD offer.
// A stale tab must refresh before opening a different price or account mode.
const rapidCents = 500
const awaitingPayment = "Waiting for Stripe to confirm your payment."

func (s *server) offer() string {
	if s.testMode() {
		return "test-usd-500"
	}
	return "live-usd-500"
}

type order struct {
	key, owner, state, session, intent, price, refund string
	created                                           int64
	amount                                            int
}
type payments interface {
	create(context.Context, order) (*stripe.CheckoutSession, error)
	get(context.Context, string) (*stripe.CheckoutSession, error)
	expire(context.Context, string) (*stripe.CheckoutSession, error)
	refundOrder(context.Context, order) (*stripe.Refund, error)
}
type gateway struct {
	client *stripe.Client
	origin string
}

func stripeGateway(c config) payments { return &gateway{stripe.NewClient(c.Stripe), c.Origin} }
func (g *gateway) create(ctx context.Context, x order) (*stripe.CheckoutSession, error) {
	params := &stripe.CheckoutSessionCreateParams{
		// Keep the merchant's Managed Payments settings. Stripe presents
		// local currencies and returns line items in the price currency.
		Mode: stripe.String("payment"), ClientReferenceID: stripe.String(x.key),
		SuccessURL:        stripe.String(g.origin + "/checkout?skin=" + x.key),
		CancelURL:         stripe.String(g.origin + "/checkout?cancel=1&skin=" + x.key),
		ExpiresAt:         stripe.Int64(x.created + 3600),
		LineItems:         []*stripe.CheckoutSessionCreateLineItemParams{{Price: stripe.String(x.price), Quantity: stripe.Int64(1)}},
		Metadata:          map[string]string{"skin": x.key},
		PaymentIntentData: &stripe.CheckoutSessionCreatePaymentIntentDataParams{Metadata: map[string]string{"skin": x.key}},
	}
	params.AddExpand("line_items")
	params.SetIdempotencyKey("skin-checkout-" + x.key)
	return g.client.V1CheckoutSessions.Create(ctx, params)
}
func (g *gateway) get(ctx context.Context, key string) (*stripe.CheckoutSession, error) {
	params := &stripe.CheckoutSessionRetrieveParams{}
	params.AddExpand("line_items")
	params.AddExpand("payment_intent")
	return g.client.V1CheckoutSessions.Retrieve(ctx, key, params)
}
func (g *gateway) expire(ctx context.Context, key string) (*stripe.CheckoutSession, error) {
	params := &stripe.CheckoutSessionExpireParams{}
	params.AddExpand("line_items")
	params.SetIdempotencyKey("skin-expire-" + key)
	return g.client.V1CheckoutSessions.Expire(ctx, key, params)
}
func (g *gateway) refundOrder(ctx context.Context, x order) (*stripe.Refund, error) {
	if x.refund != "" {
		return g.client.V1Refunds.Retrieve(ctx, x.refund, nil)
	}
	params := &stripe.RefundCreateParams{PaymentIntent: stripe.String(x.intent), Amount: stripe.Int64(int64(x.amount)), Metadata: map[string]string{"skin": x.key}}
	params.SetIdempotencyKey("skin-refund-" + x.key)
	return g.client.V1Refunds.Create(ctx, params)
}
func (s *server) testMode() bool {
	return strings.HasPrefix(s.cfg.Stripe, "sk_test_") || strings.HasPrefix(s.cfg.Stripe, "rk_test_")
}
func (s *server) paymentsEnabled(uid string) bool {
	c := s.cfg
	if s.pay == nil || c.Price != rapidCents || c.PriceID == "" || c.Signing == "" {
		return false
	}
	// A publicly usable test card must never grant the world unlimited real GPU spend.
	if s.testMode() {
		return !c.Live && uid != "" && uid == c.TestUser
	}
	return c.Live && (strings.HasPrefix(c.Stripe, "rk_live_") || strings.HasPrefix(c.Stripe, "sk_live_"))
}
func (s *server) onSale(uid string) bool {
	if !s.paymentsEnabled(uid) {
		return false
	}
	var seen int64
	return s.db.QueryRow("SELECT seen FROM workers WHERE lane='rapid'").Scan(&seen) == nil && seen+90 > s.sec()
}
func (s *server) order(key string) (o order, e error) {
	e = s.db.QueryRow(`SELECT id,uid,state,checkout,payment,amount,price,created,refund FROM skins
  WHERE id=? AND lane='rapid'`, key).Scan(&o.key, &o.owner, &o.state, &o.session, &o.intent, &o.amount, &o.price, &o.created, &o.refund)
	return
}

var inconsistent = errors.New("invalid checkout")

func (s *server) checkout(ctx context.Context, uid, key string) (string, error) {
	x, e := s.order(key)
	if e != nil || uid != x.owner || !s.paymentsEnabled(uid) || x.amount != s.cfg.Price || x.price != s.cfg.PriceID {
		return "", inconsistent
	}
	if x.state != "checkout" {
		return "", nil
	}
	var c *stripe.CheckoutSession
	if x.session != "" {
		c, e = s.pay.get(ctx, x.session)
	} else {
		c, e = s.pay.create(ctx, x)
	}
	if e != nil {
		return "", e
	}
	if e = s.applyCheckout(c, "", key); e != nil {
		return "", e
	}
	if c.Status != "open" {
		return "", nil
	}
	target, e := url.Parse(c.URL)
	if e != nil || target.Scheme != "https" || target.Host != "checkout.stripe.com" || target.User != nil {
		return "", inconsistent
	}
	return target.String(), nil
}
func (s *server) expirePayment(ctx context.Context, uid, key string) error {
	x, e := s.order(key)
	if e != nil || x.owner != uid || x.state != "checkout" || s.pay == nil {
		return inconsistent
	}
	if x.session == "" {
		if _, e = s.checkout(ctx, uid, key); e != nil {
			return e
		}
		if x, e = s.order(key); e != nil || x.session == "" {
			return inconsistent
		}
	}
	c, e := s.pay.expire(ctx, x.session)
	if e != nil {
		c, e = s.pay.get(ctx, x.session)
	}
	if e != nil || c.Status != "expired" {
		return inconsistent
	}
	return s.applyCheckout(c, "", key)
}
func (s *server) applyCheckout(c *stripe.CheckoutSession, event, key string) error {
	return s.applyEvent(c, event, key, "")
}

func (s *server) applyEvent(c *stripe.CheckoutSession, event, key string, kind stripe.EventType) error {
	if c == nil || c.ID == "" || c.Metadata["skin"] != key || c.ClientReferenceID != key || c.Mode != "payment" || c.Currency != "usd" || c.Livemode == s.testMode() {
		return inconsistent
	}
	tx, e := s.db.Begin()
	if e != nil {
		return e
	}
	defer tx.Rollback()
	var amount int
	var existing, state, intent, price string
	if e = tx.QueryRow("SELECT amount,checkout,state,payment,price FROM skins WHERE id=? AND lane='rapid'", key).Scan(&amount, &existing, &state, &intent, &price); e != nil {
		return e
	}
	// Stripe supplies expanded items on every create, retrieval and expiry.
	// A customer returning with a URL, or an unrelated equal-value payment,
	// cannot authorize fulfillment.
	if amount <= 0 || c.AmountTotal != int64(amount) || (existing != "" && existing != c.ID) ||
		c.LineItems == nil || len(c.LineItems.Data) != 1 || c.LineItems.HasMore {
		return inconsistent
	}
	item := c.LineItems.Data[0]
	if item == nil || item.Quantity != 1 || item.Price == nil || price == "" || item.Price.ID != price ||
		item.Price.Currency != "usd" || item.Price.UnitAmount != int64(amount) || item.Price.Livemode != c.Livemode || item.Price.Type != "one_time" {
		return inconsistent
	}
	if c.PaymentStatus == "paid" && c.Status != "complete" {
		return inconsistent
	}
	if event != "" {
		res, e := tx.Exec("INSERT OR IGNORE INTO receipts VALUES(?,?)", event, s.sec())
		if e != nil {
			return e
		}
		if n, _ := res.RowsAffected(); n == 0 {
			return nil
		}
	}
	if state == "checkout" {
		if _, e = tx.Exec("UPDATE skins SET checkout=? WHERE id=?", c.ID, key); e != nil {
			return e
		}
		switch {
		case c.PaymentStatus == "paid" && c.Status == "complete":
			if c.PaymentIntent == nil || c.PaymentIntent.ID == "" {
				return inconsistent
			}
			_, e = tx.Exec("UPDATE skins SET payment=?,state='queued',queued=?,label='' WHERE id=? AND state='checkout'", c.PaymentIntent.ID, s.sec(), key)
		case c.Status == "complete" && c.PaymentStatus == "unpaid":
			// Delayed methods complete Checkout before funds settle. A card
			// decline on an OPEN page is retryable. A failed async transfer
			// on a completed session returns the player to the studio.
			if kind == "checkout.session.async_payment_failed" ||
				(c.PaymentIntent != nil && (c.PaymentIntent.Status == "canceled" || c.PaymentIntent.Status == "requires_payment_method")) {
				_, e = tx.Exec("UPDATE skins SET state='failed',reference=NULL,label='Payment failed. Please try again.',finished=? WHERE id=? AND state='checkout'", s.sec(), key)
			} else {
				_, e = tx.Exec("UPDATE skins SET label=? WHERE id=? AND state='checkout'", awaitingPayment, key)
			}
		case c.Status == "expired":
			_, e = tx.Exec("UPDATE skins SET state='canceled',reference=NULL WHERE id=? AND state='checkout'", key)
		}
		if e != nil {
			return e
		}
	} else if c.PaymentStatus == "paid" && (c.PaymentIntent == nil || c.PaymentIntent.ID != intent) {
		return inconsistent
	}
	return tx.Commit()
}

func (s *server) payment(m *http.ServeMux) {
	m.HandleFunc("POST /v1/skins/{id}/checkout", s.signed(func(w http.ResponseWriter, r *http.Request, p player) {
		if s.limit(w, "checkout/"+p.ID, 18, 300) {
			return
		}
		s.skinReceipt(w, r, p, r.PathValue("id"))
	}))
	m.HandleFunc("POST /v1/stripe/webhook", func(w http.ResponseWriter, r *http.Request) {
		if s.pay == nil || s.cfg.Signing == "" {
			http.Error(w, "Disabled", 503)
			return
		}
		raw, e := io.ReadAll(http.MaxBytesReader(w, r.Body, 1<<20))
		if e != nil {
			bad(w, "Invalid event.")
			return
		}
		event, e := webhook.ConstructEvent(raw, r.Header.Get("Stripe-Signature"), s.cfg.Signing)
		if e != nil || event.ID == "" || event.Livemode == s.testMode() {
			bad(w, "Invalid event signature or mode.")
			return
		}
		switch event.Type {
		case "checkout.session.completed", "checkout.session.async_payment_failed", "checkout.session.async_payment_succeeded", "checkout.session.expired":
			var eventCopy struct {
				ID       string            `json:"id"`
				Metadata map[string]string `json:"metadata"`
			}
			if event.Data == nil || json.Unmarshal(event.Data.Raw, &eventCopy) != nil || eventCopy.ID == "" {
				bad(w, "Invalid event.")
				return
			}
			key := eventCopy.Metadata["skin"]
			if key == "" {
				ok(w, obj{"received": true})
				return
			}
			var count int
			if s.db.QueryRow("SELECT COUNT(*) FROM receipts WHERE event=?", event.ID).Scan(&count) == nil && count > 0 {
				ok(w, obj{"received": true})
				return
			}
			c, e := s.pay.get(r.Context(), eventCopy.ID)
			if e != nil || c == nil || c.ID != eventCopy.ID || s.applyEvent(c, event.ID, key, event.Type) != nil {
				problem(w, 503, "Checkout unavailable.")
				return
			}
		}
		ok(w, obj{"received": true})
	})
}
func (s *server) reconcile(ctx context.Context) {
	if s.pay == nil {
		return
	}
	rows, e := s.db.Query(`SELECT id FROM skins WHERE lane='rapid' AND ((state='failed' AND payment!='') OR
   (state='checkout' AND created<?)) ORDER BY touched,seq LIMIT 15`, s.sec()-45)
	if e != nil {
		return
	}
	var items []string
	for rows.Next() {
		var k string
		if rows.Scan(&k) == nil {
			items = append(items, k)
		}
	}
	rows.Close()
	for _, key := range items {
		x, e := s.order(key)
		if e != nil {
			continue
		}
		_, _ = s.db.Exec("UPDATE skins SET touched=? WHERE id=?", s.sec(), key)
		if x.state == "failed" && x.intent != "" {
			ref, err := s.pay.refundOrder(ctx, x)
			if err != nil || ref == nil || ref.ID == "" || (x.refund != "" && x.refund != ref.ID) || ref.Amount != int64(x.amount) || ref.Currency != "usd" || ref.PaymentIntent == nil || ref.PaymentIntent.ID != x.intent {
				continue
			}
			state, message := "failed", "Generation failed. A refund is pending."
			if ref.Status == "succeeded" {
				state = "refunded"
				message = "Generation failed. Your payment was refunded."
			}
			if ref.Status == "failed" || ref.Status == "canceled" {
				message = "Your refund needs review. Contact support."
			}
			_, _ = s.db.Exec("UPDATE skins SET state=?,refund=?,label=? WHERE id=? AND state='failed'", state, ref.ID, message, key)
		} else if x.state == "checkout" {
			if x.session != "" {
				if c, e := s.pay.get(ctx, x.session); e == nil {
					_ = s.applyCheckout(c, "", key)
				}
			} else {
				// Recover a possible response lost after create. Same idempotency key, same parameters.
				if s.sec() < x.created+86400 {
					_, _ = s.checkout(ctx, x.owner, key)
				}
				if s.sec() > x.created+3600 {
					_, _ = s.db.Exec("UPDATE skins SET state='canceled',reference=NULL WHERE id=? AND state='checkout' AND checkout=''", key)
				}
			}
		}
	}
}
func (s *server) reconcileLoop(ctx context.Context) {
	t := time.NewTicker(45 * time.Second)
	defer t.Stop()
	for {
		select {
		case <-ctx.Done():
			return
		case <-t.C:
			s.reconcile(ctx)
		}
	}
}
