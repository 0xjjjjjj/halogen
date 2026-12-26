// --load-save CARD:SLOT for the hosts: boot into a memory-card save without menu input.
#pragma once

#include <string>

class PS2Runtime;

namespace halogen::load_save {

// "DIR:N" with N in 0-3.
bool parse(const std::string &arg, std::string &card, int &slot);
void install(PS2Runtime &runtime, int slot);
// Fresh temp copy of the card (the game writes to it), file times kept; "" on failure.
std::string copyCard(const std::string &card);
// Delete a copyCard() folder (anything else is refused).
void removeCard(const std::string &copy);

} // namespace halogen::load_save
