"""A provisional muscle observation is usable only for the exact final photo."""
from hashlib import sha256
import json


def matches(path,identity):
    if not path.is_file():return False
    try:doc=json.loads(path.read_bytes())
    except (ValueError,UnicodeError):return False
    return (isinstance(doc,dict) and doc.get('photo')==identity and
            all(k in doc for k in ('mouth','tips','brows')))


def current(home):
    out=home/'marks.json'
    pending=home/'marks.proposed'
    identity=sha256((home/'acting.png').read_bytes()).hexdigest()
    if matches(out,identity):
        pending.unlink(missing_ok=True)
        return True
    if matches(pending,identity):
        pending.replace(out)
        return True
    pending.unlink(missing_ok=True)
    # Leave the previous receipt until its replacement commits atomically.
    return False
