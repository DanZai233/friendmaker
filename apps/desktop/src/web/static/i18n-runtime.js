(() => {
const LANGUAGE_STORAGE_KEY = "friend-maker.language";
const SOURCE_LANGUAGE = "zh-CN";
const ENGLISH_LANGUAGE = "en";
const { translations, patterns, preferBrowserLanguage } = window.FriendMakerLocaleCatalog;
const DEFAULT_LANGUAGE = SOURCE_LANGUAGE;

const ATTRIBUTE_NAMES = [
  "aria-label",
  "title",
  "placeholder",
  "content",
  "title",
  "data-empty-log",
  "alt",
];
const SKIP_TAGS = new Set(["SCRIPT", "STYLE", "NOSCRIPT"]);
const elementAttributeSources = new WeakMap();
const textSources = new WeakMap();
const textTranslations = new WeakMap();
const listeners = new Set();
let mutationObserver = null;
let activeLanguage = DEFAULT_LANGUAGE;
let initialized = false;

function normalizeLanguage(language) {
  if (language === "zh" || language === "zh-CN" || language === "zh-Hans") {
    return SOURCE_LANGUAGE;
  }

  if (/^en(?:-|$)/iu.test(language ?? "")) {
    return ENGLISH_LANGUAGE;
  }

  return DEFAULT_LANGUAGE;
}

function readInitialLanguage() {
  const params = new URLSearchParams(window.location.search);
  const requestedLanguage = params.get("lng") || params.get("lang");
  let storedLanguage;
  try { storedLanguage = window.localStorage?.getItem(LANGUAGE_STORAGE_KEY); } catch {}
  return normalizeLanguage(requestedLanguage || storedLanguage ||
    (preferBrowserLanguage && !/^zh(?:-|$)/iu.test(navigator.language) ? ENGLISH_LANGUAGE : DEFAULT_LANGUAGE));
}

function translateExact(value) {
  const translated = window.i18next.t(value, { defaultValue: value });
  return translated === value ? null : translated;
}

function applyPattern(value) {
  for (const [pattern, replacement] of patterns) {
    const match = value.match(pattern);

    if (!match) {
      continue;
    }

    return typeof replacement === "function"
      ? replacement(...match)
      : value.replace(pattern, replacement);
  }

  return value;
}

function preserveOuterWhitespace(source, translated) {
  const leading = source.match(/^\s*/u)?.[0] ?? "";
  const trailing = source.match(/\s*$/u)?.[0] ?? "";
  return `${leading}${translated}${trailing}`;
}

function translateText(value) {
  if (typeof value !== "string" || value.length === 0 || activeLanguage === SOURCE_LANGUAGE) {
    return value;
  }

  const normalized = value.trim().replace(/\s+/gu, " ");
  const translated = normalized && translateExact(normalized);
  if (translated) return preserveOuterWhitespace(value, translated);

  if (value.includes("\n")) {
    return value
      .split("\n")
      .map((line) => translateText(line))
      .join("\n");
  }

  const bracketMatch = value.match(/^(\[[^\]]+\]\s*)(.*)$/u);
  if (bracketMatch) {
    return `${bracketMatch[1]}${translateText(bracketMatch[2])}`;
  }

  const trimmed = value.trim();
  if (!trimmed) {
    return value;
  }

  const patterned = applyPattern(trimmed);
  if (patterned !== trimmed) {
    return preserveOuterWhitespace(value, patterned);
  }

  if (/[。！？]/u.test(trimmed)) {
    const parts = trimmed.match(/[^。！？]+[。！？]?/gu) ?? [];

    if (parts.length > 1) {
      const translatedParts = parts.map((part) => translateText(part.trim()));
      if (translatedParts.some((part, index) => part !== parts[index].trim())) {
        return preserveOuterWhitespace(value, translatedParts.join(" "));
      }
    }
  }

  return preserveOuterWhitespace(value, trimmed);
}

function shouldSkipNode(node) {
  const element = node.nodeType === Node.ELEMENT_NODE ? node : node.parentElement;
  return !element || SKIP_TAGS.has(element.tagName) || element.closest("[data-i18n-ignore]");
}

function translateTextNode(node) {
  if (shouldSkipNode(node)) {
    return;
  }

  const currentValue = node.nodeValue ?? "";
  const previousSource = textSources.get(node);
  const previousTranslation = textTranslations.get(node);
  const sourceValue =
    previousSource && currentValue === previousTranslation
      ? previousSource
      : currentValue;

  textSources.set(node, sourceValue);

  const nextValue = activeLanguage === SOURCE_LANGUAGE ? sourceValue : translateText(sourceValue);
  textTranslations.set(node, nextValue);

  if (currentValue !== nextValue) {
    node.nodeValue = nextValue;
  }
}

function translateElementAttributes(element) {
  if (shouldSkipNode(element)) {
    return;
  }

  let sources = elementAttributeSources.get(element);
  if (!sources) elementAttributeSources.set(element, sources = new Map());
  for (const attributeName of ATTRIBUTE_NAMES) {
    if (!element.hasAttribute(attributeName)) {
      continue;
    }

    const currentValue = element.getAttribute(attributeName) ?? "";
    const previous = sources.get(attributeName);
    const source = currentValue === previous?.translated ? previous.source : currentValue;
    const nextValue = translateText(source);
    sources.set(attributeName, { source, translated: nextValue });

    if (currentValue !== nextValue) {
      element.setAttribute(attributeName, nextValue);
    }
  }
}

function translateSubtree(root = document.body) {
  if (!root) {
    return;
  }

  if (root.nodeType === Node.TEXT_NODE) {
    translateTextNode(root);
    return;
  }

  if (root.nodeType !== Node.ELEMENT_NODE && root.nodeType !== Node.DOCUMENT_NODE) {
    return;
  }

  if (root.nodeType === Node.ELEMENT_NODE) {
    translateElementAttributes(root);
  }

  const walker = document.createTreeWalker(root, NodeFilter.SHOW_ELEMENT | NodeFilter.SHOW_TEXT);
  let node = walker.nextNode();

  while (node) {
    if (node.nodeType === Node.TEXT_NODE) {
      translateTextNode(node);
    } else if (node.nodeType === Node.ELEMENT_NODE) {
      translateElementAttributes(node);
    }

    node = walker.nextNode();
  }
}

function observeDom() {
  if (mutationObserver) {
    mutationObserver.disconnect();
  }

  mutationObserver = new MutationObserver((mutations) => {
    for (const mutation of mutations) {
      if (mutation.type === "characterData") {
        translateTextNode(mutation.target);
        continue;
      }

      if (mutation.type === "attributes") {
        translateElementAttributes(mutation.target);
        continue;
      }

      mutation.addedNodes.forEach((node) => translateSubtree(node));
    }
  });

  mutationObserver.observe(document.documentElement, {
    childList: true,
    subtree: true,
    characterData: true,
    attributes: true,
    attributeFilter: ATTRIBUTE_NAMES,
  });
}

function syncLanguageControls() {
  document.querySelectorAll("[data-language-select]").forEach((select) => {
    select.value = activeLanguage;
  });
}

function notifyLanguageChanged() {
  listeners.forEach((listener) => listener(activeLanguage));
}

async function changeLanguage(language) {
  activeLanguage = normalizeLanguage(language);
  await window.i18next.changeLanguage(activeLanguage);
  try { window.localStorage?.setItem(LANGUAGE_STORAGE_KEY, activeLanguage); } catch {}
  if (preferBrowserLanguage) {
    const url = new URL(window.location.href);
    if (url.searchParams.has("lang") || url.searchParams.has("lng")) {
      url.searchParams.delete("lng");
      url.searchParams.set("lang", activeLanguage);
      window.history.replaceState(null, "", url);
    }
    void window.friendMakerWindow?.setS3Language?.(activeLanguage).catch(() => {});
  }
  document.documentElement.lang = activeLanguage;
  translateSubtree(document.documentElement);
  syncLanguageControls();
  notifyLanguageChanged();
}

function setupLanguageControls() {
  document.querySelectorAll("[data-language-select]").forEach((select) => {
    select.addEventListener("change", () => {
      void changeLanguage(select.value);
    });
  });
  syncLanguageControls();
}

async function init() {
  if (initialized) {
    return window.i18next.t.bind(window.i18next);
  }

  activeLanguage = readInitialLanguage();
  await window.i18next.init({
    lng: activeLanguage,
    fallbackLng: preferBrowserLanguage ? false : "en",
    supportedLngs: [SOURCE_LANGUAGE, ENGLISH_LANGUAGE],
    resources: {
      en: { translation: translations },
      "zh-CN": { translation: {} },
    },
    ...(preferBrowserLanguage ? { keySeparator: false, nsSeparator: false } : {}),
    interpolation: { escapeValue: false },
  });
  initialized = true;
  document.documentElement.lang = activeLanguage;
  setupLanguageControls();
  translateSubtree(document.documentElement);
  observeDom();
  return window.i18next.t.bind(window.i18next);
}

window.FriendMakerI18n = {
  get language() {
    return activeLanguage;
  },
  ready: init(),
  changeLanguage,
  onLanguageChanged(listener) {
    listeners.add(listener);
    return () => listeners.delete(listener);
  },
  refresh: () => translateSubtree(document.documentElement),
  t: (key, options) => window.i18next.t(key, { defaultValue: key, ...(options ?? {}) }),
  translateText,
};

})();
