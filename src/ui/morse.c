// SPDX-License-Identifier: GPL-3.0-or-later
#include "morse.h"

const char *morse_alnum(char symbol)
{
	static const char *const code[] = { ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-",
		".-..", "--", "-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--..",
		"-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----." };
	if (symbol >= 'A' && symbol <= 'Z') return code[symbol - 'A'];
	if (symbol >= '0' && symbol <= '9') return code[26 + symbol - '0'];
	return 0;
}
