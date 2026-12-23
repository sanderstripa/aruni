# Aruni Menu System and Aruni Translate

## Translation provenance

Official upstream repositories and the Mozilla fork were inspected; compatibility
of this supplied binary with the selected current Mozilla models was verified
by real inference. Aruni wraps upstream JavaScript into a classic local script
and embeds unchanged WASM in a Blob worker. The worker avoids dynamic JavaScript
evaluation and uses the shell's restrictive CSP with `wasm-unsafe-eval`.

The model registry comes from Mozilla's public
`moz-fx-translations-data--303e-prod-translations-data/db/models.json` bucket.
`ui/translation-models.json` pins exact URLs, decompressed sizes and SHA-256
for en→ru, ru→en and de→en. German→Russian pivots through English. No language
is offered merely because a remote translator might support it.

Bergamot and Mozilla models are MPL-2.0. Bundled notices include Marian,
SentencePiece, intgemm, Apache-2.0 sentence splitting, LGPL-2.1 prefix data,
tinyld and QR generation. Exact revisions and source links are retained in
`ui/third_party/notices/THIRD-PARTY.md`; packaging includes the license files.

## Execution and data

tinyld detects a bounded sample of eligible visible text; sufficiently long
samples override incorrect HTML language hints. The target comes from the
profile's translation settings. Direct model pairs are preferred; supported
pivot routes use English. Same-language requests preserve the text.

Native download requests accept only a pinned model SHA, use the official
HTTPS bucket, omit stored credentials, reject redirects and enforce byte/time
limits. JavaScript decompresses and verifies the registry size and SHA-256 before
acknowledging the downloaded buffer to the native cache. Only acknowledged
buffers are persisted; failed validation discards the pending download.

Inference runs in one WASM worker with batches of eight and a bounded inference
cache. Models are reused between paragraphs. Jobs carry tab/document/token
guards; cancellation removes queued requests and discards stale results.
The worker is disposed when the shell closes. Available model routes are bounded
to the three pinned pairs, rather than an unbounded language inventory.

Always/never preferences are persisted in each profile's `aruni-settings.json`.
Private-tab preferences remain in memory and are discarded with that tab.
Shared downloaded model buffers contain public model files, not private page
text. QR codes are generated locally with qrcode-generator 2.0.4.
