/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// RA3LineBreaks.inl -- where a text may go on on the next line (RA3AptRender.cpp), as 1.12's text library has it: B48DC0 goes through the
// text by the characters' classes (B49BC0) and the table of two classes that meet (C95020). They are Unicode's line breaking rules (UAX 14):
// 0 opening, 1 closing, 2 quote, 3 glue, 4 no line starts with it, 5 exclamation, 6 slash, 7 comma, 8 prefix, 9 postfix, 10 digit, 11 letter,
// 12 ideograph, 13 inseparable, 14 hyphen, 15 break after, 16 break before, 17 both, 18 zero width space, 19 combining, 20 joiner,
// 21 to 25 Hangul, 27 space, 29 the end of a paragraph, 30 carriage return, 31 line feed. (Not here: 26, the languages with no spaces between
// their words, B48B90 asks Windows for; Arabic and Hebrew are letters)

namespace RA3LineBreaks
{

enum { COMBINING = 19, LETTER = 11, IDEOGRAPH = 12, COMPLEX = 26, SPACE = 27, PARAGRAPH = 29, RETURN = 30, FEED = 31 };

/// each class is a character, '0' the first
const char LATIN[] =			// (C95CB0) U+0000 ..
	"CCCCCCCCC?OCMNCCCCCCCCCCCCCCCCCCK52;89;201;87>76::::::::::77;;;5"
	";;;;;;;;;;;;;;;;;;;;;;;;;;;081;;;;;;;;;;;;;;;;;;;;;;;;;;;;;0?1;C"
	"CCCCCPCCCCCCCCCCCCCCCCCCCCCCCCCC3S9888;SS;S2;?;;98SS@;SSSSS2SSSS"
	";;;;;;;;;;;;;;;;;;;;;;;S;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;S;;;;;;;;";
const char PUNCTUATION[] =		// (C95FB0) U+2000 ..
	"???????3???BCCCC?3??ASS;22022202SS;;===?MMCCCCC399999999;22S4;;;"
	";;;;701;;;;;;;;;;;;;;;?;????;???D;";
const char KANA[] =				// (C95DB0) U+3000 ..
	"<11<<4<<0101010101<<010101014011<<<<<<<<<<CCCCCC<<<<<<<<<<<44<<<"
	";4<4<4<4<4<<<<<<<<<<<<<<<<<<<<<<<<<4<<<<<<<<<<<<<<<<<<<<<<<<<<<<"
	"<<<4<4<4<<<<<<4<<<<<<44;;CC4444<44<4<4<4<4<<<<<<<<<<<<<<<<<<<<<<"
	"<<<4<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<4<4<4<<<<<<4<<<<<<44<<<<4444<";
const char WIDE[] =				// (C95EB0) U+FF00 ..
	"<5<<89<<01<<1<1<<<<<<<<<<<44<<<5<<<<<<<<<<<<<<<<<<<<<<<<<<<0<1<<"
	"<<<<<<<<<<<<<<<<<<<<<<<<<<<0<1<0110114;4444444444;;;;;;;;;;;;;;;"
	";;;;;;;;;;;;;;;;;;;;;;;;;;;;;;44;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;<"
	"<<;;;;;;<<;;;;;;<<;;;;;;<<;;;<<<98<<<88<;;;;;;;<<<<<<<<<<CCCQSBB";
/// what two of the classes 0 to 25 do side by side: 0 and 6 a break, 1 only with a space between them, 2 and 3 what combines (2 breaks after a
/// space), 4 none
const char MEET[] =
	"44444444444444444443444444"
	"04114444010000110042400000"
	"44111444111111111142411111"
	"14111444111111111142411111"
	"04111444000000110042400000"
	"04111444000000110042400000"
	"04111444001000110042400000"
	"04111444001100110042400000"
	"14111444001110110042411111"
	"04111444000000110042400000"
	"04111444011101110042400000"
	"04111444001101110042400000"
	"04111444010001110042400000"
	"04111444000001110042400000"
	"04111444001000110042400000"
	"04111444000000110042400000"
	"14111444111111111142411111"
	"04111444000000110442400000"
	"00000000000000000040000000"
	"04111444001101110042400000"
	"14111444111111111142411111"
	"04111444010001110042400011"
	"04111444010001110042400001"
	"04111444010001110042411110"
	"04111444010001110042400011"
	"04111444010001110042400001";

int classOf(WideChar c)
{
	int k = LETTER;
	if (c < 0x100)
		k = LATIN[c] - '0';
	else if (c >= 0x3000 && c < 0x3100)
		k = KANA[c - 0x3000] - '0';
	else if (c >= 0xFF00)
		k = WIDE[c - 0xFF00] - '0';
	else if (c >= 0x4E00 && c < 0x4E00 + 0x5900)
		k = IDEOGRAPH;
	else if (c >= 0x300 && c < 0x374)
		k = COMBINING;
	else if (c >= 0x2000 && c < 0x2062)
		k = PUNCTUATION[c - 0x2000] - '0';
	else if (c >= 0xAC00 && c < 0xAC00 + 0x2BA4)
		k = 21 + ((c - 0xAC00) % 28 != 0 ? 1 : 0);
	else if (c >= 0x1100 && c < 0x1200)
		k = c < 0x1160 ? 23 : c < 0x11A8 ? 24 : 25;
	else if (c >= 0x3131 && c < 0x318F)
		k = IDEOGRAPH;
	else if ((c >= 0x483 && c < 0x48A) || (c >= 0x591 && c < 0x5D0) || (c >= 0x64B && c < 0x660))
		k = COMBINING;
	if (k == 28 || k == 32)
		return PARAGRAPH;
	return k >= 33 || k == COMPLEX ? (int)LETTER : k;
}

/// may[k]: 1 a line may end before the k-th character, 2 it ends there
void find(const WideChar *text, int count, std::vector<unsigned char> &may)
{
	may.assign(count + 1, 0);
	if (count <= 0)
		return;
	int before = classOf(text[0]), last = before;		// (B48DC0's v8, v17)
	if (before == SPACE)
		before = LETTER;
	for (int k = 1; k < count; ++k)
	{
		const int now = classOf(text[k]);
		if (before == PARAGRAPH || before == FEED || (before == RETURN && now != FEED))
		{
			may[k] = 2;
			before = now == SPACE ? (int)LETTER : now;
		}
		else if (now == PARAGRAPH || now == FEED || now == RETURN)
		{
			before = now == RETURN ? RETURN : PARAGRAPH;
		}
		else if (now != SPACE)
		{
			const char meets = MEET[26 * before + now];
			const bool apart = last == SPACE;
			if (meets == '0' || meets == '6' || (apart && (meets == '1' || meets == '2')))
				may[k] = 1;
			if ((meets != '2' && meets != '3') || apart)
				before = now;
		}
		last = now;
	}
}

}
