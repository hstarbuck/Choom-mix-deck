#pragma once
#include <cstdint>

extern "C"
{
struct ChoomState { std::uint32_t current; std::uint32_t held_from; };
struct ChoomStartupPlan
{
    std::int32_t active_deck, active_index, incoming_deck, incoming_index;
    std::uint8_t valid, incoming_already_loaded;
    std::uint8_t reserved[2];
};
struct ChoomTransitionWindow
{
    double delay_seconds, available_out_seconds, scheduled_out_seconds;
    std::uint8_t should_begin, can_schedule;
    std::uint8_t reserved[6];
};
struct ChoomHandoffPlan
{
    std::int32_t outgoing_deck, incoming_deck, next_index;
    std::uint8_t valid, has_next;
    std::uint8_t reserved[2];
};
std::uint32_t choom_automix_abi_version();
int choom_automix_state_init(ChoomState* state);
int choom_automix_state_apply(ChoomState* state, std::uint32_t event, std::uint8_t* accepted);
int choom_automix_startup_plan(std::int32_t index_a, std::int32_t index_b,
    std::uint8_t loaded_a, std::uint8_t loaded_b, std::uint8_t playing_a, std::uint8_t playing_b,
    std::int32_t sequence_size, ChoomStartupPlan* out);
int choom_automix_transition_window(double remaining, double beat, double bpm, std::int32_t beats,
    double lead, double out_seconds, ChoomTransitionWindow* out);
int choom_automix_handoff_plan(std::int32_t deck, std::int32_t current, std::int32_t size, ChoomHandoffPlan* out);
}
