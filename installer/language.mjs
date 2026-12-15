import {page} from './locales.mjs';

// Keep the port, consent and progress intact when switching language.
export function bindLanguage(onChange) {
  const link = document.getElementById('lang');
  // History changes also change the base for relative asset URLs.
  for (const asset of document.querySelectorAll('link[rel="icon"], link[rel="stylesheet"]')) {
    asset.setAttribute('href', asset.href);
  }
  function select(lang) {
    const data = page(lang);
    const url = new URL(data.path, import.meta.url);
    url.search = location.search;
    url.hash = location.hash;
    history.replaceState({ ...history.state, language: lang }, '', url);
    document.documentElement.lang = lang;
    for (const el of document.querySelectorAll('[data-i]')) {
      const value = data[el.dataset.i];
      if (el.tagName === 'META') el.content = value;
      else el.textContent = value;
    }
    document.querySelector('link[rel="canonical"]').href = data.canonical;
    document.querySelector('script[type="application/ld+json"]').textContent = JSON.stringify(data.schema);
    link.href = data.otherPath;
    link.lang = link.hreflang = data.other;
    link.textContent = data.otherLabel;
    link.setAttribute('aria-label', data.otherLanguage);
    onChange();
  }
  link.addEventListener('click', event => {
    if (event.defaultPrevented || event.button || event.ctrlKey || event.metaKey || event.shiftKey || event.altKey) return;
    event.preventDefault();
    select(link.hreflang);
  });
  if (document.documentElement.lang === 'en' && history.state?.language !== 'en' &&
      navigator.language.startsWith('es')) select('es');
}
