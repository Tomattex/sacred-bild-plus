#pragma once

// The taskbar's Collect button no longer stays pressed after a click the hero refuses (also in the original game): a
// click presses it and sends the hero the order to collect, and only the hero's taking the order let the button up
// again, 150 ms later; a hero who refuses it (fighting, among others) left it down, and the next click only let it up
// and sent nothing. The button comes up 150 ms after a refused click too now, and each click sends the order.
namespace CollectButton
{
    void install();
}
