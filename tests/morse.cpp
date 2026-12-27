// SPDX-License-Identifier: GPL-3.0-or-later
#include "../gui/morse.h"
#include <cassert>
int main()
{
	using Morse::encode;
	auto sos = encode(" sOs ");
	assert(sos.preview == "... --- ...");
	assert(sos.units == "101010001110111011100010101");
	assert(encode("... --- ...").units == sos.units);
	assert(encode("E  T").units == "10000000111");
	assert(encode(". / -").units == encode("E T").units);
	assert(encode("A0Z9").preview == ".- ----- --.. ----.");
	assert(encode(" / ").units.empty());
	assert(encode("SOS!").units.empty());
	assert(encode("A.-").units.empty());
	assert(encode("中文").units.empty());
}
