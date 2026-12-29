#pragma once
#include <cstdint>

// Fewer new sparks while very many are in the air. Fire, blood and magic of a big battle each make as many as they do alone; from some
// thousands on they hide what happens and cost time. An effect of a few sparks (a sign over a head, a missile's trail) keeps all of them.
namespace SparkLimit
{
    void install();
    // Sparks drawn, by the batcher.
    void drawn(uint32_t count);
    void onFrame();
}
