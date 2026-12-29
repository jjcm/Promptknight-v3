"""Verify one unpaid session, then expire it. Never attach a payment method."""
from pathlib import Path
import secrets,sys,time,urllib.parse
from smoke import OPS,login,request
from stripe_setup import Checkout,AMOUNT
if not __debug__ or set(sys.argv[1:])-{"--new","--live"}:raise SystemExit("Use --new or --live")
checkout=Checkout(live="--live" in sys.argv)
settings=checkout.configure()
api_call=checkout.call
# A live validation never reuses the designated private sandbox player.
user,client=login('alder' if checkout.live else 'sandbox')
receipt=request(client,'skins')
assert receipt['queue']['test']==(not checkout.live) and receipt['queue']['canPay'] and receipt['queue']['price']==AMOUNT
assert receipt['queue']['offer']==f'{checkout.mode}-usd-{AMOUNT}'
local=OPS/('checkout-attempt-'+checkout.mode+('-alder' if checkout.live else ''))
if not local.exists() or '--new' in sys.argv:local.write_text(secrets.token_hex(16))
payload=dict(request=local.read_text().strip(),lane="rapid",offer=receipt["queue"]["offer"],prompt="A six-legged jade cricket with a scarlet silk scarf")
result=request(client,"skins",payload)
assert result['state']=='checkout' and result['url'].startswith('https://checkout.stripe.com/')
sid=urllib.parse.urlsplit(result['url']).path.rsplit('/',1)[-1]
assert sid.startswith('cs_'+checkout.mode+'_')
details=api_call('checkout/sessions/'+sid)
assert details['livemode']==checkout.live and details['status']=='open' and details['currency']=='usd' and details['amount_total']==AMOUNT
assert details['metadata']['skin']==result['id']==details['client_reference_id']
assert details['success_url'].startswith('https://promptknight.fun/checkout?skin=')
line,=api_call('checkout/sessions/'+sid+'/line_items')['data']
assert line['quantity']==1 and line['price']['id']==settings['PK_PRICE_ID']
assert request(client,"skins",payload)['url']==result['url']
print('Verified',checkout.mode,'price, URL, owner, reference, quantity and idempotency.')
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
