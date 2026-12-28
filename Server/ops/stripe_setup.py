"""Create only PromptKnight's dedicated test price and sandbox callback. Never stage live keys."""
import json,os,sys
from pathlib import Path
import requests
from cloud import OPS,env
os.umask(0o077)
api="https://api.stripe.com/v1/"
secret=env(Path.home()/".env")["STRIPE_PROMPTKNIGHT_SECRET"]
if not secret.startswith("sk_test_"):raise SystemExit("A PromptKnight sandbox key is required.")
session=requests.Session()
session.auth=(secret,"")
session.headers.update({"Stripe-Version":"2026-02-25.clover"})
callback="https://promptknight.fun/v1/stripe/webhook"
product="prod_promptknight_rapid_v1"
dest=OPS/"stripe.env"
def api_call(resource,data=None,key=None,allow_missing=False):
    r=session.request("POST" if data else "GET",api+resource,timeout=20,allow_redirects=False,data=data,
            headers={"Idempotency-Key":key} if key else {})
    if not r.ok:
        if allow_missing and r.status_code==404:return {}
        e=r.json().get("error",{})
        raise SystemExit("Stripe sandbox returned "+str((r.status_code,e.get("type"),e.get("code"),e.get("param"))))
    return r.json()
def main():
    planner=json.loads((OPS/"planner-accounts.json").read_text())
    context,=[a['stripe_context'] for a in json.loads(planner["content"][0]["text"])["accounts"] if not a['livemode'] and a['name'].lower().startswith('promptknight')]
    if api_call('account')["id"]!=context:raise SystemExit("Account mismatch")
    prod=api_call("products/"+product,allow_missing=True)
    if not prod:
        prod=api_call("products",dict(id=product,name="PromptKnight • Rapid skin",
          description="One priority character generation. Win the match to keep the skin. A loss sends it to the Blender.",
          **{"default_price_data[currency]":"usd","default_price_data[unit_amount]":"200"}),"promptknight-test-price-v1")
    price=api_call("prices/"+prod['default_price'])
    assert price['active'] and not price['livemode'] and price['currency']=='usd' and price['unit_amount']==200 and price['type']=='one_time'
    saved=env(dest) if dest.exists() else {}
    hooks=[h for h in api_call("webhook_endpoints?limit=100")['data'] if h['url']==callback]
    if hooks and not saved.get('PK_WEBHOOK'):raise SystemExit("A callback already exists and requires its original signing secret.")
    if hooks:
        assert len(hooks)==1 and hooks[0]['status']=='enabled' and hooks[0]['id']==saved['PK_WEBHOOK_ID']
    else:
        events=["checkout.session."+v for v in ["completed","async_payment_failed","async_payment_succeeded","expired"]]
        hook=api_call("webhook_endpoints",{"url":callback,"enabled_events[]":events,"description":"PromptKnight sandbox checkout","api_version":"2026-02-25.clover"},"promptknight-test-hook-v1")
        saved.update(PK_WEBHOOK=hook["secret"],PK_WEBHOOK_ID=hook["id"])
    saved.update(PK_PRICE_ID=price["id"],PK_PRICE_CENTS="200")
    dest.write_text("".join(f"{k}={v}\n" for k,v in saved.items()))
    print("Sandbox verified. One $2.00 USD price, one PromptKnight webhook.")
if __name__=="__main__":main()
