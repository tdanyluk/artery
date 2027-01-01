// Ours: shows the article of a page in its place, in a calm layout. Runs in the page after Readability.js, which finds it.
// Answers with what came of it: "shown", "none", or why not. The page's own content stays in the page, hidden.
(() => {
  const CSS = `:host { all: initial; display: block; min-height: 100vh; background: #faf8f3; color: #26241f; color-scheme: light }
main { box-sizing: border-box; max-width: 44rem; margin: 0 auto; padding: 56px 24px 96px; font: 20px/1.65 Georgia, "Noto Serif", serif; overflow-wrap: break-word }
header { margin-bottom: 36px; padding-bottom: 20px; border-bottom: 1px solid #ddd8cc }
h1, h2, h3, h4 { line-height: 1.25; margin: 1.7em 0 .5em } header h1 { font-size: 38px; margin: 0 0 14px } h2 { font-size: 27px } h3, h4 { font-size: 22px }
.small, figcaption { font: 15px/1.5 "Segoe UI", "Noto Sans", sans-serif; color: #716c60 } p { margin: 0 0 1.1em } a { color: #0b6e75 }
img, video, svg, canvas { max-width: 100%; height: auto; border-radius: 4px } figure { margin: 1.8em 0 } figcaption { margin-top: 8px }
blockquote { margin: 1.5em 0; padding-left: 20px; border-left: 3px solid #29a9a1; color: #55514a }
pre, code { font: 15px/1.5 Consolas, "Noto Sans Mono", monospace; background: #efebe1; border-radius: 4px } pre { padding: 14px; overflow: auto } code { padding: 1px 4px }
table { border-collapse: collapse; font-size: 16px } td, th { border: 1px solid #ddd8cc; padding: 6px 10px; text-align: left } iframe, form, input, button { display: none }`;
  const make = (name, text, kind) => { const e = document.createElement(name); if (text) e.textContent = text; if (kind) e.className = kind; return e; };

  // What a page hangs on its elements works only with its own scripts and styles.
  function clean(root) {
    for (const e of [root, ...root.querySelectorAll('*')]) {
      if (/^(script|style|link|object|embed)$/i.test(e.localName)) { e.remove(); continue; }
      for (const a of [...e.attributes]) if (/^(on|style$|class$|id$)/i.test(a.name)) e.removeAttribute(a.name);
      if (/^\s*javascript:/i.test(e.getAttribute('href') || '')) e.removeAttribute('href');
    }
    return root;
  }

  function front(article) {
    const head = make('header'), words = article.textContent.trim().split(/\s+/).length;
    head.append(make('h1', article.title || document.title));
    const facts = [article.byline, article.siteName || location.hostname.replace(/^www\./, ''), `${Math.max(1, Math.round(words / 220))} min`];
    head.append(make('div', facts.filter(Boolean).join('  \u00b7  '), 'small'));
    return head;
  }

  function show(article) {
    const root = document.documentElement, body = document.body, box = make('artery-reader'), at = scrollY;
    const old = { root: root.getAttribute('style'), body: body.getAttribute('style') };
    const inside = box.attachShadow({ mode: 'open' }), main = make('main');
    main.append(front(article), clean(document.adoptNode(article.content)));
    main.dir = article.dir || ''; main.lang = article.lang || '';
    inside.append(make('style', CSS), main);
    body.style.setProperty('display', 'none', 'important');
    for (const [k, v] of [['overflow', 'auto'], ['height', 'auto'], ['position', 'static'], ['margin', '0'], ['padding', '0'], ['background', '#faf8f3']]) root.style.setProperty(k, v, 'important');
    root.append(box); scrollTo(0, 0);
    box.leave = () => {
      box.remove();
      for (const [e, s] of [[root, old.root], [body, old.body]]) if (s === null) e.removeAttribute('style'); else e.setAttribute('style', s);
      scrollTo(0, at);
    };
  }

  if (document.querySelector('artery-reader')) return 'shown';
  try {
    const article = new Readability(document.cloneNode(true), { serializer: e => e, keepClasses: false }).parse();
    if (!article || !article.content || article.textContent.trim().length < 200) return 'none';
    show(article);
    return 'shown';
  } catch (e) { return String(e); }
})()
