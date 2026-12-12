<?php
/* =====================================================================
 *  fw-texts.inc — user-facing texts of io.inc, fw.inc, fw-chat.inc and
 *  fw-mcp.inc in other languages than English
 *  https://github.com/shimmi2/waggle
 *
 *  Copyright 2026 Tomáš Šimek
 *  SPDX-License-Identifier: Apache-2.0
 *
 *  Load after fw.inc (or io.inc). The English text is the key; the
 *  language is chosen by fw_lang(). A missing entry stays in English.
 *  Another language: add a block, e.g. 'de' => [...]. A project adds its
 *  own texts the same way, before or after this file — its entries win:
 *      $GLOBALS['FW_TEXTS']['cs']['Book saved.'] = 'Kniha uložena.';
 * ===================================================================== */
$GLOBALS['FW_TEXTS'] = array_replace_recursive([
    'cs' => [
        'Internal server error'                       => 'Vnitřní chyba serveru',
        'Session expired, please log in again'        => 'Sezení vypršelo, přihlaste se prosím znovu',
        'Unknown operation'                           => 'Neznámá operace',
        'The service has problems, please try again shortly' => 'Služba má potíže, zkuste to prosím za chvíli',
        // chat
        'Invalid conversation'                        => 'Neplatná konverzace',
        'Empty message'                               => 'Prázdná zpráva',
        'Message is too long'                         => 'Zpráva je příliš dlouhá',
        'The conversation has ended. Send the message again to start a new one.'
                                                      => 'Konverzace už skončila. Odešlete zprávu znovu, začne nová.',
        'The agent is still working'                  => 'Agent ještě pracuje',
        'The agent is not available right now, please try again shortly'
                                                      => 'Agent teď není dostupný, zkuste to prosím za chvíli',
        'The agent was interrupted. You can continue with another message.'
                                                      => 'Agent byl přerušen. Můžete pokračovat další zprávou.',
        'Waiting for your decision in the dialog.'    => 'Čekám na vaše rozhodnutí v dialogu.',
        'Stopped.'                                    => 'Zastaveno.',
        'The model is overloaded right now, please try again shortly.'
                                                      => 'Model je teď přetížený, zkuste to prosím za chvíli.',
        'The agent could not reach the application tools.' => 'Agent se nedostal k nástrojům aplikace.',
        'The model did not respond, please try again.' => 'Model neodpověděl, zkuste to prosím znovu.',
        // MCP server, dialogy agenta
        'Prepares a question for the user'            => 'Připraví dotaz pro uživatele',
        "Waits for the user's decision"               => 'Čeká na rozhodnutí uživatele',
        'Invalid confirmation kind'                   => 'Neplatný druh potvrzení',
        'Invalid block'                               => 'Neplatný blok',
        'No steps given'                              => 'Chybí úkony',
        'The step must be confirmed by the user'      => 'Úkon musí potvrdit uživatel',
        'Invalid connection'                          => 'Neplatné připojení',
        'This request no longer exists'               => 'Tenhle dotaz už neexistuje',
        'Done'                                        => 'Hotovo',
        'Done.'                                       => 'Hotovo.',
        'Done, steps: {n}.'                           => 'Hotovo, úkonů: {n}.',
        'The remaining steps were not performed because of an error.'
                                                      => 'Zbylé úkony se kvůli chybě neprovedly.',
    ],
], $GLOBALS['FW_TEXTS'] ?? []);
