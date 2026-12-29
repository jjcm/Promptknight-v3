package main

import (
	"context"
	"errors"
	"net/http"
	"testing"
	"time"

	stripe "github.com/stripe/stripe-go/v84"
	"github.com/stripe/stripe-go/v84/webhook"
)

type stripeTest struct {
	sessions                map[string]*stripe.CheckoutSession
	created, gets, refunded int
	lost                    bool
	early                   func(*stripe.CheckoutSession)
}

func (f *stripeTest) create(_ context.Context, x order) (*stripe.CheckoutSession, error) {
	k := "cs_test_" + x.key
	if old := f.sessions[k]; old != nil {
		return old, nil
	}
	f.created++
	now := &stripe.CheckoutSession{ID: k, Mode: "payment", Status: "open", PaymentStatus: "unpaid", AmountTotal: int64(x.amount), Currency: "usd", ClientReferenceID: x.key, Metadata: map[string]string{"skin": x.key}, URL: "https://checkout.stripe.com/c/pay/" + k}
	now.LineItems = &stripe.LineItemList{Data: []*stripe.LineItem{{Quantity: 1, Price: &stripe.Price{ID: x.price, Type: "one_time", Currency: "usd", UnitAmount: int64(x.amount)}}}}
	f.sessions[k] = now
	if f.lost {
		f.lost = false
		return nil, errors.New("response lost")
	}
	if f.early != nil {
		f.early(now)
	}
	return now, nil
}
func (f *stripeTest) get(_ context.Context, k string) (*stripe.CheckoutSession, error) {
	f.gets++
	if f.sessions[k] == nil {
		return nil, errors.New("unknown payment")
	}
	return f.sessions[k], nil
}
func (f *stripeTest) expire(ctx context.Context, k string) (*stripe.CheckoutSession, error) {
	s, e := f.get(ctx, k)
	if e != nil || s.Status != "open" {
		return nil, errors.New("not open")
	}
	s.Status = "expired"
	return s, nil
}
func (f *stripeTest) refundOrder(_ context.Context, x order) (*stripe.Refund, error) {
	f.refunded++
	return &stripe.Refund{ID: "re_test", Status: "succeeded", PaymentIntent: &stripe.PaymentIntent{ID: x.intent}, Currency: "usd", Amount: int64(x.amount)}, nil
}
func paid(c *stripe.CheckoutSession) {
	c.PaymentStatus = "paid"
	c.Status = "complete"
	c.PaymentIntent = &stripe.PaymentIntent{ID: "pi_" + c.ClientReferenceID}
}
func (a *testAPI) sandbox() (*stripeTest, string) {
	p, key := a.account("Tester")
	a.cfg.Stripe = "sk_test_fixture"
	a.cfg.Signing = "whsec_fixture"
	a.cfg.PriceID = "price_fixture"
	a.cfg.TestUser = p.ID
	f := &stripeTest{sessions: map[string]*stripe.CheckoutSession{}}
	a.pay = f
	return f, key
}
func (a *testAPI) hook(status int, id, kind string, c *stripe.CheckoutSession, secret string) {
	a.Helper()
	data := encode(obj{"object": "event", "api_version": stripe.APIVersion, "type": kind, "id": id, "livemode": c.Livemode, "data": obj{"object": obj{"id": c.ID, "metadata": c.Metadata}}})
	signed := webhook.GenerateTestSignedPayload(&webhook.UnsignedPayload{Secret: secret, Payload: data, Timestamp: time.Now()})
	res := a.roundtrip(http.MethodPost, "/v1/stripe/webhook", "", data, map[string]string{"Stripe-Signature": signed.Header})
	if res.Code != status {
		a.Fatalf("hook got %d want %d", res.Code, status)
	}
}
func TestPaymentAndRefund(t *testing.T) {
	a := testServer(t)
	f, tester := a.sandbox()
	_, ordinary := a.account("Normal")
	request := obj{"lane": "rapid", "offer": a.offer(), "request": id(16), "prompt": "Six-legged cricket", "rig": "biped"}
	a.call(409, tester, "skins", request)
	rk := a.cfg.RapidKey
	a.call(200, rk, "worker/claim", obj{})
	a.call(409, ordinary, "skins", request)
	first := a.call(200, tester, "skins", request)
	k := first["id"].(string)
	if first["url"] == nil || a.call(200, tester, "skins", request)["url"] != first["url"] || f.created != 1 {
		t.Fatal("double order")
	}
	if a.call(200, rk, "worker/claim", obj{})["job"] != nil {
		t.Fatal("unpaid request accepted")
	}
	a.call(404, ordinary, "skins/"+k+"/checkout", obj{})
	session := f.sessions["cs_test_"+k]
	paid(session)
	a.hook(400, "evt_01", "checkout.session.completed", session, "invalid")
	for _, alter := range []func(*stripe.CheckoutSession){
		func(c *stripe.CheckoutSession) { c.AmountTotal = 199 },
		func(c *stripe.CheckoutSession) { c.ID = "cs_different" },
		func(c *stripe.CheckoutSession) { c.Livemode = true },
		func(c *stripe.CheckoutSession) { c.Currency = "gbp" },
		func(c *stripe.CheckoutSession) { c.LineItems = nil },
		func(c *stripe.CheckoutSession) { c.LineItems = &stripe.LineItemList{Data: []*stripe.LineItem{nil}} },
		func(c *stripe.CheckoutSession) {
			changed := *c.LineItems.Data[0]
			changed.Quantity = 2
			c.LineItems = &stripe.LineItemList{Data: []*stripe.LineItem{&changed}}
		},
		func(c *stripe.CheckoutSession) {
			item := *c.LineItems.Data[0]
			price := *item.Price
			price.ID = "price_wrong_five"
			item.Price = &price
			c.LineItems = &stripe.LineItemList{Data: []*stripe.LineItem{&item}}
		},
		func(c *stripe.CheckoutSession) { c.ClientReferenceID = "other" },
		func(c *stripe.CheckoutSession) { c.PaymentIntent = nil },
	} {
		clone := *session
		alter(&clone)
		if a.applyCheckout(&clone, "evt_01", k) == nil {
			t.Fatal("invalid receipt accepted")
		}
	}
	if a.call(200, rk, "worker/claim", obj{})["job"] != nil {
		t.Fatal("invalid payment")
	}
	a.hook(200, "evt_01", "checkout.session.completed", session, a.cfg.Signing)
	reads := f.gets
	a.hook(200, "evt_01", "checkout.session.completed", session, a.cfg.Signing)
	if f.gets != reads {
		t.Fatal("duplicate webhook not deduplicated")
	}
	if a.call(200, a.cfg.FreeKey, "worker/claim", obj{})["job"] != nil {
		t.Fatal("wrong lane")
	}
	if a.call(200, tester, "skins", request)["url"] != nil {
		t.Fatal("second checkout after payment")
	}
	a.call(409, tester, "skins/"+k+"/cancel", obj{})
	job := a.call(200, rk, "worker/claim", obj{})["job"].(obj)
	a.call(409, tester, "skins/"+k+"/cancel", obj{})
	if job["rig"] != "auto" {
		t.Fatal("Rapid jobs must detect the body automatically")
	}
	if job["id"] != k {
		t.Fatal("wrong paid job")
	}
	a.call(200, rk, "worker/tick", obj{"id": k, "lease": job["lease"], "state": "failed"})
	a.reconcile(t.Context())
	a.reconcile(t.Context())
	a.hook(200, "evt_02", "checkout.session.expired", session, a.cfg.Signing)
	if a.skinList(tester)[0].(obj)["state"] != "refunded" || f.refunded != 1 {
		t.Fatal("payment refund failed")
	}
	if a.call(200, rk, "worker/claim", obj{})["job"] != nil {
		t.Fatal("duplicate paid fulfillment")
	}
}

func TestPaymentResumeCancelAndEarlyWebhook(t *testing.T) {
	a := testServer(t)
	f, k := a.sandbox()
	a.call(200, a.cfg.RapidKey, "worker/claim", obj{})
	req := obj{"request": id(16), "lane": "rapid", "offer": a.offer(), "prompt": "A lantern knight"}
	f.lost = true
	a.call(503, k, "skins", req)
	a.step.Add(46)
	a.reconcile(t.Context())
	x := a.call(200, k, "skins", req)
	if x["url"] == nil || f.created != 1 {
		t.Fatal("cannot resume session")
	}
	a.call(200, k, "skins/"+x["id"].(string)+"/cancel", obj{})
	if len(a.skinList(k)) > 0 {
		t.Fatal("cancel did not clear job")
	}
	req["request"] = id(16)
	f.early = func(c *stripe.CheckoutSession) {
		paid(c)
		a.hook(200, "evt_early", "checkout.session.completed", c, a.cfg.Signing)
	}
	a.call(200, k, "skins", req)
	if a.skinList(k)[0].(obj)["state"] != "queued" {
		t.Fatal("lost early webhook")
	}
	a.step.Add(120)
	if a.onSale(a.cfg.TestUser) {
		t.Fatal("selling with worker offline")
	}
}

func TestPaymentRapidDelivery(t *testing.T) {
	for _, mode := range []string{"live", "test"} {
		t.Run(mode, func(t *testing.T) {
			a := testServer(t)
			f, actor := a.sandbox()
			wk := a.cfg.RapidKey
			if mode == "live" {
				a.cfg.Live = true
				a.cfg.Stripe = "rk_live_fixture"
				a.cfg.TestUser = ""
				f.early = func(c *stripe.CheckoutSession) {
					c.Livemode = true
					c.LineItems.Data[0].Price.Livemode = true
				}
			}
			a.call(200, wk, "worker/claim", obj{})
			queue := a.call(200, actor, "skins", nil)["queue"].(obj)
			if queue["price"] != float64(500) || queue["offer"] != mode+"-usd-500" || queue["canPay"] != true || queue["test"] != (mode == "test") {
				t.Fatal("wrong offer")
			}
			req := obj{"request": id(16), "lane": "rapid", "prompt": "Sky manta in autumn colours"}
			for _, invalid := range []string{"", "test-usd-200", "live-usd-200", "bogus-usd-500"} {
				req["offer"] = invalid
				a.call(409, actor, "skins", req)
			}
			if f.created != 0 || len(a.skinList(actor)) != 0 {
				t.Fatal("created a checkout at an unconfirmed price")
			}
			req["offer"] = queue["offer"]
			k := a.call(200, actor, "skins", req)["id"].(string)
			c := f.sessions["cs_test_"+k]
			c.Status = "complete"
			c.PaymentIntent = &stripe.PaymentIntent{ID: "pi_" + k, Status: "processing"}
			a.hook(200, "evt_start", "checkout.session.completed", c, a.cfg.Signing)
			if a.skinList(actor)[0].(obj)["processing"] != true || a.call(200, wk, "worker/claim", obj{})["job"] != nil {
				t.Fatal("pending payment must not reserve GPU time")
			}
			paid(c)
			a.hook(200, "evt_paid", "checkout.session.async_payment_succeeded", c, a.cfg.Signing)
			a.hook(200, "evt_paid", "checkout.session.async_payment_succeeded", c, a.cfg.Signing)
			j := a.call(200, wk, "worker/claim", obj{})["job"].(obj)
			if j["id"] != k {
				t.Fatal("wrong job")
			}
			lease := j["lease"].(string)
			a.uploadFile(200, wk, k, lease, "skin", testBundle(k))
			a.uploadFile(200, wk, k, lease, "portrait", reference())
			finish := obj{"id": k, "lease": lease, "state": "ready", "title": "Cloud"}
			a.call(200, wk, "worker/tick", finish)
			a.call(200, wk, "worker/tick", finish)
			a.hook(200, "evt_late", "checkout.session.completed", c, a.cfg.Signing)
			a.reconcile(t.Context())
			if a.call(200, actor, "locker?draw=1", nil)["assigned"].(obj)["id"] != k || f.refunded != 0 ||
				a.call(200, wk, "worker/claim", obj{})["job"] != nil || f.created != 1 {
				t.Fatal("paid skin not delivered exactly once")
			}
		})
	}
}

func TestPaymentBankFailure(t *testing.T) {
	a := testServer(t)
	f, actor := a.sandbox()
	wk := a.cfg.RapidKey
	a.call(200, wk, "worker/claim", obj{})
	req := obj{"request": id(16), "lane": "rapid", "prompt": "A navy bird", "offer": a.offer()}
	k := a.call(200, actor, "skins", req)["id"].(string)
	c := f.sessions["cs_test_"+k]
	c.Status = "complete"
	a.hook(200, "evt_fail", "checkout.session.async_payment_failed", c, a.cfg.Signing)
	a.hook(200, "evt_start_late", "checkout.session.completed", c, a.cfg.Signing)
	a.reconcile(t.Context())
	if a.skinList(actor)[0].(obj)["state"] != "failed" || a.call(200, wk, "worker/claim", obj{})["job"] != nil || f.refunded != 0 {
		t.Fatal("unpaid failure must not produce work or a refund")
	}
}
