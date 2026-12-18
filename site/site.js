const copy = {
  en: {
    skip:'Skip to content', github:'GitHub ↗', eyebrow:'OPEN-SOURCE E-READER FIRMWARE · XTEINK X3',
    heroTitle:'A reader that<br><em>leaves room</em><br>for reading.',
    heroIntro:'CrossPoint is a calm, capable firmware fork for the Xteink X3. Built for books, your language, and a device that remains yours.',
    download:'View releases', explore:'Explore the edition ↓', heroAlt:'CrossPoint running on an Xteink e-reader',
    imageCaption:'A reader should feel like a page, not a dashboard.',
    heroNote:'Made with the ESP32-C3 X3 in mind: 16 MB flash, no PSRAM, and no unnecessary weight.',
    featureEyebrow:'THE READER, RECONSIDERED', featuresTitle:'The essentials<br>are not basic.',
    f1Title:'Read in your language',
    f1Text:'The English interface is available. Simplified Chinese and Japanese translations are in the source; built-in CJK UI fonts and full reading-font setup are still in development and are not part of a verified device release.',
    f2Title:'Designed for the X3',
    f2Text:'A practical fork focused on the Xteink X3 and its ESP32-C3 limits: careful flash use, no assumed PSRAM, and a firmware that respects the hardware.',
    f3Title:'Built around reading',
    f3Text:'Formats and reading functions depend on the current fork build. Check its README and release notes before relying on a specific format or feature.',
    f4Title:'Open source, in the open',
    f4Text:'Follow the public source and release history. This page does not present features still under development as already shipped.',
    languageEyebrow:'THREE LANGUAGES, ONE READER', languageTitle:'The interface<br>meets the page.',
    languageText:'English is available. Simplified Chinese and Japanese translations are in the source; built-in CJK UI fonts and automatic full reading-font installation are still in development and have not been verified in a device release.',
    fontGuide:'Read the font guide ↗',
    languageCaption:'The full CJK font workflow is still being developed. Full reading fonts are intended for SD-card storage to preserve limited firmware space.',
    workflowEyebrow:'WITHOUT A WALL AROUND YOUR BOOKS', workflowTitle:'Your library,<br>your way.',
    w1Title:'Bring a book', w1Text:'Check the current fork README and release notes for import and transfer paths supported by your firmware build.',
    w2Title:'Set up your reader', w2Text:'Available controls and settings depend on the device and firmware build; use the matching guide for your version.',
    w3Title:'Follow your build', w3Text:'Use release notes for your exact firmware version as the source of truth for supported reading functions and data workflows.',
    openEyebrow:'A FORK WITH A CLEAR FOCUS', openTitle:'Open firmware.<br><em>Considered for X3.</em>',
    openText:'This independent CrossPoint edition is maintained for people reading on Xteink X3 devices. Its source is public, its direction is visible, and its limits are stated plainly.',
    source:'Read the source', issues:'Follow development ↗', footer:'An independent X3-focused fork · A project by Cheyan', top:'Back to top ↑'
  },
  zh: {
    skip:'跳到正文', github:'GitHub ↗', eyebrow:'开源电子阅读器固件 · XTEINK X3',
    heroTitle:'让阅读<br><em>留有余地</em><br>。',
    heroIntro:'CrossPoint 是为 Xteink X3 打造的轻巧而完整的固件分支。为书、你的语言，以及始终属于你的设备而做。',
    download:'查看固件版本', explore:'了解这个版本 ↓', heroAlt:'CrossPoint 在 Xteink 阅读器上运行',
    imageCaption:'阅读器应该像一页纸，而不是控制面板。',
    heroNote:'面向 ESP32-C3 X3：16 MB Flash、没有 PSRAM，尽量不增加多余负担。',
    featureEyebrow:'重新想象阅读器', featuresTitle:'重要的体验，<br>不该被简化。',
    f1Title:'用熟悉的语言阅读',
    f1Text:'目前提供英语界面。源码中已有简体中文和日语翻译；中日文内置 UI 字体与完整阅读字体安装流程仍在开发，尚未作为已验证的正式设备固件发布。',
    f2Title:'围绕 X3 打磨',
    f2Text:'专注 Xteink X3 与 ESP32-C3 的实际限制：谨慎使用 Flash，不假设存在 PSRAM，让固件适应硬件。',
    f3Title:'为阅读而做',
    f3Text:'具体支持的格式和阅读功能取决于当前 fork 固件构建。使用某项格式或功能前，请先查看该版本的 README 与发布说明。',
    f4Title:'开放源码，进展可见',
    f4Text:'可查看公开源码和发布记录。本页不会把仍在开发中的功能写成已经发布的固件特性。',
    languageEyebrow:'三种语言，同一台阅读器', languageTitle:'让界面文字<br>自然落在纸上。',
    languageText:'目前提供英语界面。源码中已有简体中文和日语翻译；中日文 UI 字体及完整阅读字体自动安装流程仍在开发，尚未在正式设备固件中完成验证。',
    fontGuide:'阅读字体指南 ↗',
    languageCaption:'完整的中日文字体流程仍在开发中。完整阅读字体计划放在 SD 卡，以节省有限的固件空间。',
    workflowEyebrow:'让书自由留在你手中', workflowTitle:'整理书库，<br>按你的习惯。',
    w1Title:'把书放进来', w1Text:'请查看当前 fork 的 README 和发布说明，确认你的固件构建实际支持哪些导入与传书方式。',
    w2Title:'按版本设置阅读器', w2Text:'可用控件和设置取决于设备与固件构建，请参考对应版本的使用指南。',
    w3Title:'以发布版本为准', w3Text:'具体的阅读功能与数据流程，请以所安装固件版本的发布说明为准。',
    openEyebrow:'目标清晰的固件分支', openTitle:'开放固件。<br><em>为 X3 细细打磨。</em>',
    openText:'这是独立维护、面向 Xteink X3 阅读者的 CrossPoint 版本。源码公开，开发方向清晰，能力边界也如实说明。',
    source:'查看源代码', issues:'关注开发进度 ↗', footer:'独立维护的 X3 专注分支 · Cheyan 项目', top:'回到顶部 ↑'
  },
  ja: {
    skip:'本文へ移動', github:'GitHub ↗', eyebrow:'オープンソース電子書籍リーダー・ファームウェア · XTEINK X3',
    heroTitle:'読む時間に、<br><em>余白を。</em>',
    heroIntro:'CrossPoint は Xteink X3 のための、軽やかで頼れるファームウェア・フォークです。本と、あなたの言葉と、あなたの手元に残る端末のために。',
    download:'リリースを見る', explore:'このエディションについて ↓', heroAlt:'Xteink リーダーで動作する CrossPoint',
    imageCaption:'リーダーは、ダッシュボードではなく一枚のページのように。',
    heroNote:'ESP32-C3 搭載の X3 を想定。16 MB フラッシュ、PSRAM なし。余計な重さは加えません。',
    featureEyebrow:'読むことから、考え直す', featuresTitle:'大切な機能は、<br>削らない。',
    f1Title:'自分の言葉で読む',
    f1Text:'現在は英語 UI を提供しています。ソースには簡体字中国語と日本語の翻訳があります。CJK UI フォントと本文用フォントの導入機能は開発中で、正式な端末向けリリースでは未検証です。',
    f2Title:'X3 のために設計',
    f2Text:'Xteink X3 と ESP32-C3 の制約に向き合う実用的なフォーク。フラッシュを節約し、PSRAM を前提にせず、ハードウェアを尊重します。',
    f3Title:'読むことを中心に',
    f3Text:'利用できる形式や読書機能は、現在の fork のビルドによって異なります。特定の機能を使う前に、その版の README とリリースノートをご確認ください。',
    f4Title:'ソースを公開、進捗も公開',
    f4Text:'ソースコードとリリース履歴を公開しています。開発中の機能を、すでに出荷済みのファームウェア機能として紹介することはありません。',
    languageEyebrow:'三つの言語、一つのリーダー', languageTitle:'画面の言葉も、<br>本のページへ。',
    languageText:'現在は英語 UI を提供しています。ソースには簡体字中国語と日本語の翻訳があります。CJK UI フォントと本文用フォントの自動導入は開発中で、正式な端末向けリリースでは未検証です。',
    fontGuide:'フォントガイドを読む ↗',
    languageCaption:'CJK フォントの導入機能は開発中です。本文用フォントは、限られたファームウェア領域を守るため SD カードに置く予定です。',
    workflowEyebrow:'本を閉じ込めない', workflowTitle:'本棚も読み方も、<br>自分らしく。',
    w1Title:'本を持ち込む', w1Text:'現在の fork の README とリリースノートで、お使いのビルドが対応する取り込み・転送方法をご確認ください。',
    w2Title:'ビルドに合わせて設定', w2Text:'利用できる操作や設定は端末とファームウェアのビルドによって異なります。対応するガイドをご覧ください。',
    w3Title:'リリース版を確認', w3Text:'読書機能やデータの扱いは、お使いのファームウェア版のリリースノートをご確認ください。',
    openEyebrow:'焦点のはっきりしたフォーク', openTitle:'オープンなファームウェア。<br><em>X3 と丁寧に向き合う。</em>',
    openText:'Xteink X3 で読む人のために独立して保守する CrossPoint エディションです。ソースを公開し、開発方針と対応範囲を明確にしています。',
    source:'ソースコードを見る', issues:'開発を追う ↗', footer:'X3 を中心に独立開発 · Cheyan のプロジェクト', top:'ページ上部へ ↑'
  }
};
function setLanguage(lang) {
  const strings = copy[lang] || copy.en;
  document.documentElement.lang = lang === 'zh' ? 'zh-CN' : lang === 'ja' ? 'ja' : 'en';
  document.querySelectorAll('[data-i18n]').forEach(el => {
    const value = strings[el.dataset.i18n];
    if (value !== undefined) el.textContent = value;
  });
  document.querySelectorAll('[data-i18n-html]').forEach(el => {
    const value = strings[el.dataset.i18nHtml];
    if (value !== undefined) el.innerHTML = value;
  });
  document.querySelectorAll('[data-i18n-alt]').forEach(el => {
    const value = strings[el.dataset.i18nAlt];
    if (value !== undefined) el.alt = value;
  });
  document.querySelectorAll('[data-lang]').forEach(btn => {
    btn.setAttribute('aria-pressed', String(btn.dataset.lang === lang));
  });
  try { localStorage.setItem('crosspoint-site-language', lang); } catch {}
}
document.querySelectorAll('[data-lang]').forEach(button => {
  button.addEventListener('click', () => setLanguage(button.dataset.lang));
});
let initial = 'en';
try {
  const requested = new URLSearchParams(location.search).get('lang');
  const saved = localStorage.getItem('crosspoint-site-language');
  if (requested && copy[requested]) initial = requested;
  else if (saved && copy[saved]) initial = saved;
  else if (navigator.language?.startsWith('ja')) initial = 'ja';
  else if (navigator.language?.startsWith('zh')) initial = 'zh';
} catch {}
setLanguage(initial);
