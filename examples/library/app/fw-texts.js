/* =====================================================================
 *  fw-texts.js — user-facing texts of fw.js, fw-agent.js and fw-chat.js
 *  in other languages than English
 *  https://github.com/shimmi2/waggle
 *
 *  Copyright 2026 Tomáš Šimek
 *  SPDX-License-Identifier: Apache-2.0
 *
 *  Load right after fw.js. The English text is the key; the language is
 *  Fw.lang (Fw.init({ lang }) or <html lang>). A missing entry is shown in
 *  English. Another language: add a block, e.g. de: {...}. A project adds
 *  its own texts after this file:
 *      Object.assign(Fw.texts.cs, { 'Book saved.': 'Kniha uložena.' });
 * ===================================================================== */
(function (T, add) {
    for (var l in add) T[l] = Object.assign(add[l], T[l]);   // entries set earlier win
})(window.Fw.texts, {
    cs: {
        'Unknown protocol version: {v}':                  'Neznámá verze protokolu: {v}',
        'Connection to the server failed: {error}':       'Spojení se serverem selhalo: {error}',
        'Invalid server response':                        'Neplatná odpověď serveru',
        'Invalid fragment address':                       'Neplatná adresa fragmentu',
        'Fragment from a foreign origin refused ({origin})': 'Fragment z cizího původu odmítnut ({origin})',
        'HTTP {status} while loading {url}':              'HTTP {status} při načítání {url}',
        'Really perform this action?':                    'Opravdu provést tuto akci?',
        'OK':                                             'OK',
        'Reject':                                         'Zamítnout',
        'Why not? (optional)':                            'Proč ne? (nepovinné)',
        'Details':                                        'Podrobnosti',
        'check passed':                                   'kontrola prošla',
        'The agent wants to change the screen':           'Agent chce změnit obrazovku',
        'The agent wants to change data':                 'Agent chce provést změnu v datech',
        'Connection to the agent was lost.':              'Spojení s agentem se přerušilo.'
    }
});
