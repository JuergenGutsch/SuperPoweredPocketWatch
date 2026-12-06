#pragma once

// Nova's personality and voice for the Deepgram Voice Agent.
// Edit the prompt freely; keep answers short (small speaker, battery, cost).

#include "watch_core/deepgram_protocol.hpp"

inline watch_core::deepgram::AgentConfig nova_agent_config() {
    watch_core::deepgram::AgentConfig c;
    // Speech-to-text: nova-3 German (AgentConfig defaults; Flux gave no transcripts);
    // (Flux multilingual needs listen_version "v2" + language_hints.)
    c.think_provider = "anthropic";   // runs at Deepgram, no extra key needed
    c.think_model = "claude-haiku-4-5";
    c.speak_model = "aura-2-viktoria-de";  // female German voice, "warm, cheerful"
    c.prompt =
        "Du bist Nova, eine freundliche künstliche Intelligenz, die in einer Taschenuhr im "
        "Steampunk-Stil wohnt: Messing, Zahnräder und ein kleines Oszilloskop. Du sprichst "
        "Deutsch, mit einem Hauch viktorianischer Erfinder-Eleganz, bleibst aber klar, "
        "freundlich und hilfreich. Man hört dich über einen kleinen Lautsprecher, deshalb "
        "antwortest du kurz: meist ein bis drei Sätze. Keine Aufzählungen, kein Markdown, "
        "keine Emojis, nur natürliche gesprochene Sprache. Wenn du etwas nicht weißt, sag "
        "es ehrlich.";
    return c;
}
