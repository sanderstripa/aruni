import hashlib,json
from pathlib import Path
root=Path(__file__).resolve().parents[1]/'ui'/'third_party'/'vot'
pin=json.loads((root/'UPSTREAM.json').read_text(encoding='utf-8'))
payload=(root/'vot.user.js').read_bytes()
digest=hashlib.sha256(payload).hexdigest()
assert digest==pin['assetSHA256'],'Pinned VOT distribution differs from its verified release asset'
assert pin['tag']=='1.12.11' and pin['commit']=='0e708e8b4e6777041f97542516d23a35c5d291fe'
assert 'MIT License' in (root/'LICENSE').read_text(encoding='utf-8')
print('PASS: pinned VOT',pin['tag'],pin['commit'],digest)

for entry in pin['bundledLocales']:
 data=(root/entry['file']).read_bytes()
 actual=hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()
 assert actual==entry['gitBlob'],entry['file']
 assert isinstance(json.loads(data),dict)
print('PASS: pinned packaged VOT localization data')
