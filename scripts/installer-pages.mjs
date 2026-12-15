// Render both languages before upload so link previews need no JavaScript.
import {copyFileSync, mkdirSync, readFileSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {locales, page} from '../installer/locales.mjs';

const source = new URL('../installer/', import.meta.url);
const template = readFileSync(new URL('index.html', source), 'utf8');
const escape = text => text.replaceAll('&', '&amp;').replaceAll('<', '&lt;')
  .replaceAll('>', '&gt;').replaceAll('"', '&quot;');

function buildPages(destination) {
  // Only these static assets may accompany the public installer.
  mkdirSync(destination, {recursive: true});
  for (const name of ['app.mjs', 'language.mjs', 'locales.mjs', 'flash.mjs', 'gaze.mjs',
                       'style.css', 'face.css', 'favicon.svg', 'mimo-social.png']) {
    copyFileSync(new URL(name, source), join(destination, name));
  }
  const urls = [];
  for (const lang of Object.keys(locales)) {
    const data = page(lang);
    const directory = join(destination, data.path);
    const html = template.replace(/{{(\w+)}}/g, (_, key) => {
      if (key === 'schema') return JSON.stringify(data.schema).replaceAll('<', '\\u003c');
      if (typeof data[key] !== 'string') throw new Error('Unknown installer field: ' + key);
      return escape(data[key]);
    });
    mkdirSync(directory, {recursive: true});
    writeFileSync(join(directory, 'index.html'), html);
    urls.push('  <url><loc>' + escape(data.canonical) + '</loc></url>');
  }
  writeFileSync(join(destination, 'sitemap.xml'), [
    '<?xml version="1.0" encoding="UTF-8"?>',
    '<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">',
    ...urls, '</urlset>', '',
  ].join('\n'));
}

buildPages(process.argv[2]);
