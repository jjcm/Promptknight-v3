package main

import (
	"os"
	"strings"
	"testing"

	stripe "github.com/stripe/stripe-go/v84"
)

// Explicit operator test. No webhooks, worker, accounts or player data are
// necessary to exercise the real SDK refund path with Stripe's test card.
func TestStripeSandboxRefund(t *testing.T) {
	sk := os.Getenv("PK_REFUND_SANDBOX")
	if sk == "" {
		t.Skip("requires a Stripe test secret")
	}
	if !strings.HasPrefix(sk, "sk_test_") && !strings.HasPrefix(sk, "rk_test_") {
		t.Fatal("refusing any key outside the sandbox")
	}
	g := stripeGateway(config{Stripe: sk}).(*gateway)
	ctx := t.Context()
	x := order{key: "p" + id(16), amount: rapidCents}
	p := &stripe.PaymentIntentCreateParams{
		Amount: stripe.Int64(int64(x.amount)), Currency: stripe.String("usd"),
		Confirm: stripe.Bool(true), PaymentMethod: stripe.String("pm_card_visa"),
		PaymentMethodTypes: stripe.StringSlice([]string{"card"}),
		Metadata:           map[string]string{"skin": x.key, "fixture": "server-refund"},
	}
	p.SetIdempotencyKey("fixture-charge-" + x.key)
	pi, err := g.client.V1PaymentIntents.Create(ctx, p)
	if err != nil || pi.Livemode || pi.Status != "succeeded" || pi.AmountReceived != int64(x.amount) {
		t.Fatal("sandbox charge failed")
	}
	x.intent = pi.ID
	first, err := g.refundOrder(ctx, x)
	if err != nil || first.Status != "succeeded" || first.Amount != pi.AmountReceived ||
		first.Currency != "usd" || first.PaymentIntent == nil || first.PaymentIntent.ID != pi.ID {
		t.Fatal("incorrect sandbox refund")
	}
	retry, err := g.refundOrder(ctx, x)
	if err != nil || first.ID != retry.ID {
		t.Fatal("sandbox refund retry was not idempotent")
	}
	x.refund = first.ID
	settled, err := g.refundOrder(ctx, x)
	if err != nil || settled.Status != "succeeded" || settled.ID != first.ID {
		t.Fatal("could not reconcile refund")
	}
}
