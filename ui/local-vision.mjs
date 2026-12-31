const resources = new URL('./third_party/vision/', import.meta.url);

const visionUrls = new Set([
  'zxing-reader.js', 'tesseract.min.js', 'tesseract-worker.min.js'
].map(name => new URL(name, resources).href));
const policy = globalThis.trustedTypes?.createPolicy('aruni-vision', {
  createScriptURL(url) {
    if (!visionUrls.has(url)) throw new TypeError('Blocked vision script URL');
    return url;
  }
});
if (policy) globalThis.aruniVisionScriptPolicy = policy;

const scripts = new Map();
function library(name, globalName) {
  if (!scripts.has(name)) {
    const load = new Promise((resolve, reject) => {
      const script = document.createElement('script');
      const url = new URL(name, resources).href;
      script.src = policy ? policy.createScriptURL(url) : url;
      script.onload = () => resolve(globalThis[globalName]);
      script.onerror = () => {
        script.remove();
        reject(new Error('Local vision library could not load'));
      };
      document.head.append(script);
    }).catch(error => {
      scripts.delete(name);
      throw error;
    });
    scripts.set(name, load);
  }
  return scripts.get(name);
}

let readerConfigured = null;
async function loadResource(name) {
  return Uint8Array.fromBase64(await window.browserShell.loadVisionResource(name));
}

export async function readQRCodes(image) {
  const zxing = await library('zxing-reader.js', 'ZXingWASM');
  if (!readerConfigured) {
    readerConfigured = loadResource('qr-engine').then(wasmBinary => {
      zxing.prepareZXingModule({overrides: {wasmBinary}});
    }).catch(error => {
      readerConfigured = null;
      throw error;
    });
  }
  await readerConfigured;
  const results = await zxing.readBarcodes(image, {
    formats: ['QRCode'], tryHarder: true, tryRotate: true, tryInvert: true,
    maxNumberOfSymbols: 32
  });
  return results.filter(result => result.isValid && result.text).map(result => result.text);
}

export async function recognizeText(image) {
  const tesseract = await library('tesseract.min.js', 'Tesseract');
  const languages = await Promise.all(['eng','rus'].map(async code => ({
    code, data: await loadResource('ocr-'+code),
  })));
  const worker = await tesseract.createWorker(languages, 1, {
    workerPath: new URL('tesseract-worker.min.js', resources).href,
    corePath: new URL('tesseract-core-lstm.wasm.js', resources).href,
    workerBlobURL: false, cacheMethod: 'none'
  });
  try {
    const {data} = await worker.recognize(image);
    return data.text;
  } finally {
    await worker.terminate();
  }
}
