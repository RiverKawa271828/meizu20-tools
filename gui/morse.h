// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>

namespace Morse {
struct Message {
	std::string preview;
	std::string units; // '1' = mark, '0' = space
};

inline Message encode(const std::string &input)
{
	static constexpr const char *codes[] = {
		".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---",
		"-.-", ".-..", "--", "-.", "---", ".--.", "--.-", ".-.", "...", "-",
		"..-", "...-", ".--", "-..-", "-.--", "--..",
		"-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----."
	};
	Message result;
	const bool raw = input.find_first_not_of(".- /") == std::string::npos;
	int gap = 0;
	for (char c : input) {
		if (c == ' ' || (raw && c == '/')) {
			if (gap != 7)
				gap = raw && c == ' ' ? 3 : 7;
			continue;
		}
		if (c >= 'a' && c <= 'z')
			c -= 'a' - 'A';
		std::string symbols;
		if (raw)
			symbols = c;
		else if (c >= 'A' && c <= 'Z')
			symbols = codes[c - 'A'];
		else if (c >= '0' && c <= '9')
			symbols = codes[26 + c - '0'];
		else
			return {};
		for (char symbol : symbols) {
			if (!result.units.empty()) {
				result.units.append(gap, '0');
				if (gap > 1)
					result.preview += gap == 7 ? " / " : " ";
			}
			result.preview += symbol;
			result.units.append(symbol == '.' ? 1 : 3, '1');
			gap = 1;
		}
		if (!raw)
			gap = 3;
	}
	return result;
}
}
