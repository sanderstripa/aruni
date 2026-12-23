import {addWebUiListener, sendWithPromise} from 'chrome://resources/js/cr.js';

window.aruniHomeRequest = ({request, onSuccess, onFailure}) => {
  Promise.resolve().then(() => {
    const {action, payload} = JSON.parse(request);
    return sendWithPromise('aruniHome', action, payload);
  }).then(value => onSuccess(JSON.stringify(value)), error => {
    onFailure(400, String(error?.message ?? error));
  });
};

await import('./home-i18n.js');
await import('./home.js');
addWebUiListener('aruni-home-settings', state => window.aruniHomeApply?.(state));
addWebUiListener('aruni-home-voice', phase => window.aruniHomeVoicePhase?.(phase));
