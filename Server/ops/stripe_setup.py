"""Provision a versioned one-time price and a single signed checkout callback.

The default is the private sandbox. --live explicitly selects the separate
PromptKnight merchant. Neither command charges a payment method.
"""
import argparse
import json
import os
from pathlib import Path
import tempfile

import requests

from cloud import OPS, env

CALLBACK = "https://promptknight.fun/v1/stripe/webhook"
API_VERSION = "2026-02-25.clover"  # stripe-go/v84
PRODUCT = "prod_promptknight_rapid_usd5"
AMOUNT = 500
# The paid service is cloud-hosted personal image and character generation.
# Only a reference and generated model enter the game. No model weights ship.
CATEGORY = "txcd_10105001"
EVENTS = ["checkout.session." + v for v in (
    "completed", "async_payment_failed", "async_payment_succeeded", "expired")]


def require(ok, reason):
    if not ok:
        raise SystemExit(reason)


class Checkout:
    def __init__(self, live=False):
        self.live = live
        self.mode = "live" if live else "test"
        self.dest = OPS / ("stripe-live.env" if live else "stripe.env")
        name = "STRIPE_PROMPTKNIGHT_" + ("LIVE_" if live else "") + "SECRET"
        self.secret = env(Path.home() / ".env")[name]
        require(self.secret.startswith(("sk_" + self.mode + "_", "rk_" + self.mode + "_")),
                "Unexpected Stripe credential mode")
        self.session = requests.Session()
        self.session.auth = (self.secret, "")
        self.session.headers.update({"Stripe-Version": API_VERSION})

    def call(self, resource, data=None, key=None, allow_missing=False):
        r = self.session.request("POST" if data else "GET", "https://api.stripe.com/v1/" + resource,
                                 timeout=20, allow_redirects=False, data=data,
                                 headers={"Idempotency-Key": key} if key else {})
        if r.status_code >= 300:
            if allow_missing and r.status_code == 404:
                return {}
            e = r.json().get("error", {})
            raise SystemExit("Stripe " + self.mode + " returned " +
                             str((r.status_code, e.get("type"), e.get("code"), e.get("param"))))
        return r.json()

    def verify_account(self):
        planner = json.loads((OPS / "planner-accounts.json").read_text())
        sandbox, = [a["stripe_context"] for a in json.loads(planner["content"][0]["text"])["accounts"]
                    if not a["livemode"] and a["name"].lower().startswith("promptknight")]
        current = self.call("account")
        profile = current.get("business_profile") or {}
        if self.live:
            require(current["id"] != sandbox and profile.get("name", "").lower() == "promptknight"
                    and (profile.get("url") or "").rstrip("/") == "https://promptknight.fun"
                    and current["charges_enabled"] and current["payouts_enabled"]
                    and current["capabilities"]["card_payments"] == "active",
                    "Check the PromptKnight merchant identity and payment capabilities.")
        else:
            require(current["id"] == sandbox, "Sandbox account mismatch")
        return current["id"]

    def configure(self, provision=False):
        account = self.verify_account()
        existing = env(self.dest) if self.dest.exists() else {}
        require(existing.get("PK_STRIPE_ACCOUNT", account) == account, "Stripe account changed")
        prod = self.call("products/" + PRODUCT, allow_missing=provision)
        if not prod and provision:
            prod = self.call("products", {
                "id": PRODUCT, "name": "PromptKnight • Rapid skin", "tax_code": CATEGORY,
                "default_price_data[tax_behavior]": "inclusive",
                "description": "One priority skin generation. Win to keep it. A loss sends it to the Blender. Full refund if generation fails.",
                "default_price_data[currency]": "usd", "default_price_data[unit_amount]": str(AMOUNT),
            }, "promptknight-" + self.mode + "-rapid-500-v1")
        require(prod["active"] and prod["id"] == PRODUCT and prod["livemode"] == self.live,
                "Invalid rapid product")
        price = self.call("prices/" + prod["default_price"])
        require(price["active"] and price["livemode"] == self.live and price["currency"] == "usd"
                and price["unit_amount"] == AMOUNT and price["type"] == "one_time"
                and price["product"] == PRODUCT and price["billing_scheme"] == "per_unit",
                "Rapid product price mismatch")
        # Confine any upgrade to the purpose-built $5 product and price.
        if provision and not prod.get("tax_code"):
            prod = self.call("products/" + PRODUCT, {"tax_code": CATEGORY},
                             "promptknight-" + self.mode + "-rapid-500-category")
        if provision and price["tax_behavior"] == "unspecified":
            price = self.call("prices/" + price["id"], {"tax_behavior": "inclusive"},
                              "promptknight-" + self.mode + "-inclusive-" + price["id"])
        require(prod.get("tax_code") == CATEGORY and price["tax_behavior"] == "inclusive",
                "Check the digital service category and tax-inclusive USD price")
        result = self.call("webhook_endpoints?limit=100")
        require(not result["has_more"], "Review the full webhook list before continuing")
        hooks = [h for h in result["data"] if h["url"] == CALLBACK]
        if not hooks and provision:
            hook = self.call("webhook_endpoints", {
                "url": CALLBACK, "enabled_events[]": EVENTS,
                "description": "PromptKnight " + self.mode + " checkout", "api_version": API_VERSION,
            }, "promptknight-" + self.mode + "-checkout-500-v1")
            existing.update(PK_WEBHOOK=hook["secret"], PK_WEBHOOK_ID=hook["id"])
        else:
            require(len(hooks) == 1, "Check number of PromptKnight checkout callbacks")
            hook, = hooks
        require(hook["status"] == "enabled" and hook["api_version"] == API_VERSION
                and hook["livemode"] == self.live and set(hook["enabled_events"]) == set(EVENTS)
                and hook["id"] == existing.get("PK_WEBHOOK_ID")
                and existing.get("PK_WEBHOOK", "").startswith("whsec_"),
                "Check webhook registration, mode, events, version and local signing secret")
        values = dict(PK_STRIPE_ACCOUNT=account, PK_WEBHOOK=existing["PK_WEBHOOK"], PK_WEBHOOK_ID=hook["id"],
                      PK_PRICE_ID=price["id"], PK_PRICE_CENTS=str(AMOUNT), PK_STRIPE_MODE=self.mode)
        if provision:
            with tempfile.NamedTemporaryFile(dir=OPS, delete=False, mode="w") as out:
                out.write("".join(f"{k}={v}\n" for k, v in values.items()))
                out.flush()
                os.fsync(out.fileno())
            os.replace(out.name, self.dest)
        else:
            require(existing == values, "Check local Stripe configuration before deployment")
        return values


if __name__ == "__main__":
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--live", action="store_true")
    parser.add_argument("--check", action="store_true", help="Verify existing resources without changes")
    args = parser.parse_args()
    checkout = Checkout(args.live)
    checkout.configure(provision=not args.check)
    print(f"Verified {checkout.mode} one-time USD {AMOUNT/100:.2f} price and signed callback.")
