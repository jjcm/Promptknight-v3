"""End-to-end sandbox session. Never send a payment method or request metered fulfillment."""
from pathlib import Path
import secrets,sys,time,urllib.parse
from smoke import OPS,login,request
from stripe_setup import api_call,env
user,client=login('sandbox')
receipt=request(client,'skins')
assert receipt['queue']['test'] and receipt['queue']['canPay']
local=OPS/'checkout-attempt'
if not local.exists() or '--new' in sys.argv:local.write_text(secrets.token_hex(16))
payload=dict(request=local.read_text().strip(),lane="rapid",prompt="A six-legged jade cricket with a scarlet silk scarf")
result=request(client,"skins",payload)
assert result['state']=='checkout' and result['url'].startswith('https://checkout.stripe.com/')
sid=urllib.parse.urlsplit(result['url']).path.rsplit('/',1)[-1]
assert sid.startswith('cs_test_')
details=api_call('checkout/sessions/'+sid)
assert not details['livemode'] and details['status']=='open' and details['currency']=='usd' and details['amount_total']==200
assert details['metadata']['skin']==result['id']==details['client_reference_id']
assert details['success_url'].startswith('https://promptknight.fun/checkout?skin=')
line,=api_call('checkout/sessions/'+sid+'/line_items')['data']
assert line['quantity']==1 and line['price']['id']==env(OPS/'stripe.env')['PK_PRICE_ID']
assert request(client,"skins",payload)['url']==result['url']
print("Verified sandbox price, URL, owner, reference, quantity and idempotency.")
request(client,"skins/"+result['id']+"/cancel",{})
assert api_call('checkout/sessions/'+sid)['status']=='expired'
assert not any(j['id']==result['id'] for j in request(client,"skins")['skins'])
print('Expired without payment or metered work.')
for pause in (1,3,8,15,30):
    time.sleep(pause)
    events=api_call('events?limit=10&type=checkout.session.expired')['data']
    event=next((e for e in events if e['data']['object']['id']==sid),None)
    if event and not event['pending_webhooks']:
        print('Stripe reports successful delivery of the expiry event.')
        break
else:raise SystemExit('Check the webhook delivery state')
