%top {
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
#if !defined(__llvm__) && !defined(__clang__)
#	pragma GCC diagnostic ignored "-Wredundant-tags"
#	pragma GCC diagnostic ignored "-Wuseless-cast"
#endif
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wzero-as-null-pointer-constant"
#endif    // __GNUC__
}

%{
/**
 **	Uclex.ll - Usecode lexical scanner.
 **
 **	Written: 12/30/2000 - JSF
 **/

/*
Copyright (C) 2000-2022 The Exult Team

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
*/

#include "ucfun.h"
#include "ucloc.h"
#include "ucparse.h"

#include <cerrno>
#include <cctype>
#include <climits>
#include <cstdint>
#include <cstring>
#include <limits>
#include <set>
#include <string>
#include <vector>

#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif    // __GNUC__

#define YY_USER_ACTION Uc_location::advance(yytext, yyleng); yylloc = Uc_parser_location::current();

using std::string;

static bool finish_include();
static void end_location();
static Uc_location comment_start;

extern std::vector<char*> include_dirs;    // -I directories.

/*
 *	Want a stack of files for implementing '#include'.
 */
std::vector<Uc_location*>    locstack;
std::vector<YY_BUFFER_STATE> bufstack;
std::set<string>             inclfiles;

/*
 *	Parse out a name in quotes.
 *
 *	Output:	->name, with a null replacing the ending quote.
 *		0 if not found.
 */

static char* Find_name(
		char*  name,
		char*& ename    // ->null at end of name returned.
) {
	while (*name && std::isspace(static_cast<unsigned char>(*name))) {
		name++;
	}
	if (*name != '"') {
		return nullptr;
	}
	name++;          // Point to name.
	ename = name;    // Find end.
	while (*ename && *ename != '"') {
		ename++;
	}
	if (!*ename) {
		return nullptr;
	}
	*ename = 0;
	return name;
}

/*
 *	Set location from a preprocessor string.
 */

static void Set_location(char* text    // ->first digit of line #.
) {
	char* name;
	errno = 0;
	const long line = strtol(text, &name, 10);
	if (errno == ERANGE || name == text || line <= 0 || line >= INT_MAX) {
		Uc_location::yyerror("invalid line number in #line directive");
		return;
	}
	char* ename;
	name = Find_name(name, ename);
	if (!name) {
		Uc_location::yyerror("expected a quoted filename after line number");
		return;
	}
	// cout << "Setting location at line " << line - 1 << endl;
	//  We're 0-based.
	Uc_location::set_cur(name, line - 1);
}


/*
 *	Include another source. Each file is included ONCE.
 *
 * Forward declaration for function moved to end of file to fix  macos builds usaing flex 2.6.11
 */

static void Include(char* yytext);


/*
 *	Handle #game directive.
 */

static void Set_game(char* yytext    // Contains name.
) {
	char* ename;
	char* name = Find_name(yytext, ename);
	if (!name) {
		Uc_location::yyerror("expected a quoted game name after #game");
	} else if (strcmp(name, "blackgate") == 0) {
		Uc_function::set_intrinsic_type(Uc_function::bg);
	} else if (strcmp(name, "serpentisle") == 0) {
		Uc_function::set_intrinsic_type(Uc_function::si);
	} else if (strcmp(name, "serpentbeta") == 0) {
		Uc_function::set_intrinsic_type(Uc_function::sib);
	} else {
		Uc_location::yyerror(
				"expected \"blackgate\", \"serpentisle\", or \"serpentbeta\" after #game");
	}
}

/*
 *	Handle #strictbraces directive.
 */

static void Set_strict_mode(char* yytext    // Contains name.
) {
	char* ename;
	char* name = Find_name(yytext, ename);
	if (!name) {
		Uc_location::yyerror("expected a quoted Boolean value after #strictbraces");
	} else if (strcmp(name, "true") == 0) {
		Uc_location::set_strict_mode(true);
	} else if (strcmp(name, "false") == 0) {
		Uc_location::set_strict_mode(false);
	} else {
		Uc_location::yyerror(
				"expected \"true\" or \"false\" after #strictbraces");
	}
}

/*
 *	Handle #autonumber directive
 */

static void Set_autonum(char* text    // Contains number.
) {
	char* name;
	errno = 0;
	const long fun_number = strtol(text, &name, 0);
	while (std::isspace(static_cast<unsigned char>(*name))) { ++name; }
	if (errno == ERANGE || name == text || fun_number <= 0 || fun_number > INT_MAX
			|| (*name && strncmp(name, "//", 2) != 0)) {
		Uc_location::yyerror("expected a function number in the range 1..2147483647 after #autonumber");
		return;
	}

	Uc_function_symbol::set_last_num(fun_number - 1);
}

static void Set_directive(char* text) {
	char* argument = text + 1;
	while (std::isspace(static_cast<unsigned char>(*argument))) { ++argument; }
	if (std::isdigit(static_cast<unsigned char>(*argument))) {
		Set_location(argument);
		return;
	}
	char* end = argument;
	while (*end && !std::isspace(static_cast<unsigned char>(*end))) { ++end; }
	const std::string directive(argument, end);
	if (directive == "include") { Include(end); }
	else if (directive == "line") { Set_location(end); }
	else if (directive == "game") { Set_game(end); }
	else if (directive == "autonumber") { Set_autonum(end); }
	else if (directive == "strictbraces") { Set_strict_mode(end); }
	else if (!directive.empty()) { Uc_location::yywarning(Uc_location::Warning::unknown_directives, "unknown directive '#%s' ignored", directive.c_str()); }
}

static int Integer_literal(const char* text, int base) {
	errno = 0;
	const unsigned long long value = strtoull(text, nullptr, base);
	if (errno == ERANGE || value > UINT32_MAX) {
		Uc_location::yyerror("integer literal '%s' is too large for a 32-bit usecode integer", text);
		return 0;
	}
	// Preserve hexadecimal bit patterns without an out-of-range signed cast.
	return value <= INT32_MAX ? static_cast<int>(value)
			: static_cast<int>(static_cast<int64_t>(value) - (INT64_C(1) << 32));
}

/*
 *	Get the length of the valid UTF-8 sequence at 'text', which starts with a
 *	byte >= 0x80. Overlong forms, surrogates, values above U+10FFFF and
 *	truncated sequences are invalid.
 *
 *	Output:	Length of the sequence (2-4), or 0 if it is not valid UTF-8.
 */
static size_t Utf8_sequence_length(const char* text) {
	const auto* bytes = reinterpret_cast<const unsigned char*>(text);
	size_t      length;
	unsigned    lowest;    // Smallest code point that needs this many bytes.
	unsigned    code;
	if (bytes[0] >= 0xC2 && bytes[0] <= 0xDF) {
		length = 2;
		lowest = 0x80;
		code   = bytes[0] & 0x1F;
	} else if ((bytes[0] & 0xF0) == 0xE0) {
		length = 3;
		lowest = 0x800;
		code   = bytes[0] & 0x0F;
	} else if (bytes[0] >= 0xF0 && bytes[0] <= 0xF4) {
		length = 4;
		lowest = 0x10000;
		code   = bytes[0] & 0x07;
	} else {
		return 0;
	}
	for (size_t i = 1; i < length; i++) {
		if ((bytes[i] & 0xC0) != 0x80) {    // Also catches the terminating null.
			return 0;
		}
		code = (code << 6) | (bytes[i] & 0x3F);
	}
	if (code < lowest || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) {
		return 0;
	}
	return length;
}
/*
 *	Make a copy of a string, interpreting '\' codes.
 *
 *	Output:	->allocated string.
 */

char* Handle_string(
		const char* from,    // Ends with a '"'.
		size_t      length) {
	const Uc_location token_location;
	const char* begin = from - 1; // Include the opening quote in offsets.
	char* to  = new char[length];    // (Bigger than needed.)
	char* str = to;

	// Note: strings from the official translations can contain almost all
	// control characters. So we can only filter out nulls here.
	// Bytes at or above 0x80 must form valid UTF-8.
	// TODO: Let UCC specify a codepage for source files, a codepage for output,
	// and convert between them here. Once this is done, default to UTF-8 for
	// source and the "code page" of the official U7/SI translations.
	while (*from && *from != '\"') {
		if (static_cast<unsigned char>(*from) >= 0x80) {
			const size_t seq = Utf8_sequence_length(from);
			if (seq == 0) {
				token_location.at_offset(begin, from - begin)
						.error("invalid UTF-8 byte 0x%02X in string literal; source files must be UTF-8",
								static_cast<unsigned>(static_cast<unsigned char>(*from)));
				*to++ = *from++;
				// Report the whole malformed sequence once.
				while ((static_cast<unsigned char>(*from) & 0xC0) == 0x80) {
					*to++ = *from++;
				}
			} else {
				for (size_t i = 0; i < seq; i++) {
					*to++ = *from++;
				}
			}
			continue;
		}
		if (*from != '\\') {
			*to++ = *from++;
			continue;
		}
		const auto escape_location = token_location.at_offset(begin, from - begin, 2);
		switch (*++from) {
		case 'n':
			*to++ = '\n';
			break;
		case 't':
			*to++ = '\t';
			break;
		case 'r':
			*to++ = '\r';
			break;
		case '\"':
		case '\'':
		case '\\':
			*to++ = *from;
			break;
		case '{': {
			// We know that this will be of the form \\{xxx}
			// where xxx is one of dot, ea, ee, ng, st, or th.
			const char* term = from;
			while (*term != '\0' && *term != '"' && *term != '}') {
				++term;
			}
			if (*term != '}') {
				// Just in case.
				escape_location.error(
						"unterminated rune escape sequence; expected '}' after '\\{'");
				*to++ = '{';
				break;
			}
			std::string escape(from + 1, term);
			if (escape == "dot") {
				*to++ = '|';
			} else if (escape == "ea") {
				*to++ = '+';
			} else if (escape == "ee") {
				*to++ = ')';
			} else if (escape == "ng") {
				*to++ = '*';
			} else if (escape == "st") {
				*to++ = ',';
			} else if (escape == "th") {
				*to++ = '(';
			} else {
				{
					// Just in case.
					escape_location.error(
							"invalid rune escape sequence '\\{%s}'; expected dot, ea, ee, ng, st, or th",
							escape.c_str());
					*to++ = '{';
					break;
				}
			}
			from = term;
			break;
		}
		default: {
			const unsigned byte = static_cast<unsigned char>(*from);
			if (byte < 32 || byte >= 127) {
				escape_location.warning(Uc_location::Warning::unknown_escape_sequence,
						"unknown escape sequence '\\x%02X'; use '\\\\' for a literal backslash", byte);
			} else {
				escape_location.warning(Uc_location::Warning::unknown_escape_sequence,
						"unknown escape sequence '\\%c'; use '\\\\' for a literal backslash", *from);
			}
			*to++ = '\\';
			if (byte >= 0x80) {
				// Leave the byte for the UTF-8 check at the top of the loop.
				continue;
			}
			*to++ = *from;
			break;
		}
		}
		++from;
	}
	*to = 0;
	return str;
}

void assert_no_embedded_nulls(const char* strval, size_t length) {
	if (length != strlen(strval) + 1) {
		Uc_location().at_offset(strval - 1, strlen(strval) + 1).error("NUL byte in string literal");
	}
}

void assert_ascii_clean(const char* text) {
	const unsigned chr = static_cast<unsigned char>(*text);
	Uc_location::yyerror("invalid byte 0x%02X outside a string literal", chr);
}

#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
#if !defined(__llvm__) && !defined(__clang__)
#	pragma GCC diagnostic ignored "-Wredundant-tags"
#endif
#pragma GCC diagnostic ignored "-Wnull-dereference"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wzero-as-null-pointer-constant"
#if !defined(__llvm__) && !defined(__clang__)
#	pragma GCC diagnostic ignored "-Wuseless-cast"
#else
#	pragma GCC diagnostic ignored "-Wunneeded-internal-declaration"
#endif
#endif    // __GNUC__

%}

%option nounput
%option noyy_top_state

%option stack
%x comment
%s fun_id
%s in_script
%s in_loop
%s in_conversation
%s in_breakable

string_literal		\"([^"\\]|\\(.|\n))*\"
unterminated_string	\"([^"\\]|\\(.|\n))*(\\)?
control_chars		[\x00-\x08\x0B\x0C\x0E-\x1F]
non_ascii_chars		[\x80-\xFF]
invalid_chars		{control_chars}|{non_ascii_chars}

%%

{invalid_chars}		{ assert_ascii_clean(yytext); }

if		return IF;
else		return ELSE;
return		return RETURN;
while		return WHILE;
do		return DO;
for		return FOR;
in		return UCC_IN;
with		return WITH;
to		return TO;
var		return VAR;
void	return VOID;
alias	return ALIAS;
struct	return STRUCT;
int		return UCC_INT;
char	return UCC_CHAR;
byte	return UCC_BYTE;
long	return UCC_LONG;
const		return UCC_CONST;
string		return STRING;
enum		return ENUM;
declare		return DECLARE_;
assume_script	return ASSUME_SCRIPT;
extern		return EXTERN;
true		return UCTRUE;
false		return UCFALSE;
case		return CASE;
static		return STATIC_;
class		return CLASS;
new			return NEW;
delete		return DELETE;
switch		return SWITCH;
default		return DEFAULT;
always		return ALWAYS;
attend		return ATTEND;
forever		return FOREVER;
breakable	return BREAKABLE;

converse	return CONVERSE;
endconv		return ENDCONV;
user_choice	return CHOICE;
nested		return NESTED;
say		return SAY;
show		return SHOW;
remove		return REMOVE;
add		return ADD;
hide		return HIDE;
run_script	return RUNSCRIPT;
message		return MESSAGE;
response	return RESPONSE;
script		return SCRIPT;
after		return AFTER;
ticks		return TICKS;
minutes		return MINUTES;
hours		return HOURS;
event		return EVENT;
gflags		return FLAG;
item		return ITEM;
goto		return GOTO;
try			return TRY;
catch		return CATCH;
abort		return ABORT;
throw		return THROW;
".original"	return ORIGINAL;
nobreak		return NOBREAK;
<fun_id>{
"shape#"	return SHAPENUM;
"object#"	return OBJECTNUM;
"id#"	return IDNUM;
}
break		return BREAK;
continue	return CONTINUE;

<in_conversation>{
fallthrough	return FALLTHROUGH;
}
					/* Script commands. */
<in_script>{
raw		return RAW;
nop		return NOP;
nop2		return NOP2;
nohalt		return NOHALT;
next		return NEXT;
finish		return FINISH;
resurrect	return RESURRECT;
reset	return RESET;
repeat		return REPEAT;
wait		return WAIT;
rise		return RISE;
descent		return DESCEND;
frame		return FRAME;
hatch		return HATCH;
setegg		return SETEGG;
previous	return PREVIOUS;
cycle		return CYCLE;
step		return STEP;
music		return MUSIC;
call		return CALL;
speech		return SPEECH;
sfx		return SFX;
face		return FACE;
weather		return WEATHER;
hit		return HIT;
attack		return ATTACK;
near	return NEAR;
far		return FAR;
actor		return ACTOR;
north		return NORTH;
south		return SOUTH;
east		return EAST;
west		return WEST;
nw		return NW;
ne		return NE;
sw		return SW;
se		return SE;
standing	return STANDING;
step_right	return STEP_RIGHT;
step_left	return STEP_LEFT;
ready		return READY;
raise_1h	return RAISE_1H;
reach_1h	return REACH_1H;
strike_1h	return STRIKE_1H;
raise_2h	return RAISE_2H;
reach_2h	return REACH_2H;
strike_2h	return STRIKE_2H;
sitting		return SITTING;
bowing		return BOWING;
kneeling	return KNEELING;
sleeping	return SLEEPING;
cast_up		return CAST_UP;
cast_out	return CAST_OUT;
cached_in		return CACHED_IN;
party_near		return PARTY_NEAR;
avatar_near		return AVATAR_NEAR;
avatar_far		return AVATAR_FAR;
avatar_footpad	return AVATAR_FOOTPAD;
party_footpad	return PARTY_FOOTPAD;
something_on	return SOMETHING_ON;
external_criteria	return EXTERNAL_CRITERIA;
normal_damage	return NORMAL_DAMAGE;
fire_damage		return FIRE_DAMAGE;
magic_damage	return MAGIC_DAMAGE;
lightning_damage	return LIGHTNING_DAMAGE;
poison_damage	return POISON_DAMAGE;
starvation_damage	return STARVATION_DAMAGE;
freezing_damage	return FREEZING_DAMAGE;
ethereal_damage	return ETHEREAL_DAMAGE;
sonic_damage	return SONIC_DAMAGE;
}


"&&"		return AND;
"||"		return OR;
"!"		return NOT;

[a-zA-Z_][a-zA-Z0-9_]*	{
			if (std::strcmp(yytext, "UNKNOWN") == 0) {
				Uc_location::yyerror("identifier 'UNKNOWN' is reserved; unknown intrinsics require an explicit intrinsic number");
			}
			yylval.strval = strdup(yytext);
			return IDENTIFIER;
		}
{string_literal}		{
			// Remove starting quote.
			const char* strval = yytext + 1;
			assert_no_embedded_nulls(strval, yyleng);
			yylval.strval      = Handle_string(strval, yyleng);
			return STRING_LITERAL;
		}
{string_literal}\*		{
			// Remove starting quote.
			const char* strval = yytext + 1;
			// Detect null characters.
			assert_no_embedded_nulls(strval, yyleng);
			yylval.strval      = Handle_string(strval, yyleng);
			return STRING_PREFIX;
		}
{unterminated_string}	{
			Uc_location::yyerror("unterminated string literal; expected '\"'");
			yylval.strval = new char[1]{};
			return STRING_LITERAL;
		}
[0-9]+			{
			yylval.intval = Integer_literal(yytext, 10);
			return INT_LITERAL;
		}
0[xX][0-9a-fA-F]+		{
			yylval.intval = Integer_literal(yytext, 16);
			return INT_LITERAL;
		}

[0-9][a-zA-Z0-9_]*	{
			Uc_location::yyerror("invalid integer literal '%s'", yytext);
			yylval.intval = 0;
			return INT_LITERAL;
		}

"=="			{ return EQUALS; }
"!="			{ return NEQUALS; }
"<="			{ return LTEQUALS; }
">="			{ return GTEQUALS; }
"->"			{ return UCC_POINTS; }
"::"			{ return UCC_SCOPE; }
"<<"			{ return UCC_INSERT; }
"+="			{ return ADD_EQ; }
"-="			{ return SUB_EQ; }
"*="			{ return MUL_EQ; }
"/="			{ return DIV_EQ; }
"%="			{ return MOD_EQ; }
"&="			{ return AND_EQ; }

\#[^\n]*\n?	{
			const auto* nul = static_cast<const char*>(memchr(yytext, 0, yyleng));
			if (nul) { Uc_location().at_offset(yytext, nul - yytext).error("NUL byte in directive"); }
			else { Set_directive(yytext); }
		}

[ \t\r]+					/* Ignore spaces. */
"//"[^\n]*					/* Comments. */
"//"[^\n]*\n		/* Comments, including newline. */
"/*"			{ comment_start = Uc_location(); yy_push_state(comment); }

<comment>{control_chars}	{ assert_ascii_clean(yytext); }
<comment>[^*\n\x00]*				/* All but '*'. */
<comment>[^*\n\x00]*\n			/* Comment line. */
<comment>"*"+[^*/\n\x00]*			/* *'s not followed by '/'. */
<comment>"*"+[^*/\n\x00]*\n		/* Comment line. */
<comment>"*"+"/"			yy_pop_state();
<comment><<EOF>>			{
			comment_start.error("unterminated block comment; expected '*/'");
			yy_pop_state();
			if (!finish_include()) { end_location(); yyterminate(); }
		}
\n			/* Newline. */
.			return *yytext;
<<EOF>>			{
			if (!finish_include()) {
				end_location();
				yyterminate();
			}
		}


%%

#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif    // __GNUC__

static void end_location() {
	auto loc = Uc_location::next_location();
	Uc_location::set_cur(loc.get_source(), loc.get_line(), loc.get_column());
	yylloc = Uc_parser_location::current();
}

static bool finish_include() {
	if (locstack.empty()) { return false; }
	Uc_location* loc = locstack.back();
	locstack.pop_back();
	Uc_location::set_cur(loc->get_source(), loc->get_line(), loc->get_column());
	delete loc;
	fclose(yyin);
	yy_delete_buffer(YY_CURRENT_BUFFER);
	yy_switch_to_buffer(bufstack.back());
	bufstack.pop_back();
	return true;
}

// Preserve the complete stack: nested scripts, loops, and conversations can
// change both the current mode and the modes below it during a statement.
std::vector<int> save_lex_state() {
	std::vector<int> states;
	for (int i = 0; i < yy_start_stack_ptr; ++i) {
		states.push_back(yy_start_stack[i]);
	}
	states.push_back(YYSTATE);
	return states;
}

void restore_lex_state(const std::vector<int>& states) {
	yy_start_stack_ptr = 0;
	BEGIN(states.front());
	for (size_t i = 1; i < states.size(); ++i) {
		yy_push_state(states[i]);
	}
}

void reset_lex_state() {
	yy_start_stack_ptr = 0;
	BEGIN(INITIAL);
}

/*
 *	Start/end 'script' mode.
 */
void start_script() {
	yy_push_state(in_script);
}

void end_script() {
	yy_pop_state();
}

void start_loop() {
	yy_push_state(in_loop);
}

void end_loop() {
	yy_pop_state();
}

void start_converse() {
	yy_push_state(in_conversation);
}

void end_converse() {
	yy_pop_state();
}

void start_breakable() {
	yy_push_state(in_breakable);
}

void end_breakable() {
	yy_pop_state();
}

void start_fun_id() {
	yy_push_state(fun_id);
}

void end_fun_id() {
	yy_pop_state();
}

bool can_break() {
	const int state = YYSTATE;
	return state == in_loop || state == in_conversation
		   || state == in_breakable;
}

bool can_continue() {
	const int state = YYSTATE;
	return state == in_loop || state == in_conversation;
}

extern "C" int yywrap() {
	return 1;
} /* Stop at EOF. */


/*
 *	Include another source. Each file is included ONCE.
 */

static void Include(char* yytext    // ->text containing name.
) {
	if (bufstack.size() > 20) {
		Uc_location::yyerror("include nesting exceeds the limit of 21 files");
		return;
	}
	char* ename;
	char* name = Find_name(yytext, ename);
	if (!name) {
		Uc_location::yyerror("expected a quoted filename after #include");
		return;
	}
	// Check if file has already been included.
	auto it = inclfiles.find(name);
	if (it != inclfiles.end()) {
		return;
	}
	string source_path(name);
	FILE* include_file = fopen(name, "r");
	// Look in -I list if not found here.
	if (include_file == nullptr) {
		for (char* dir : include_dirs) {
			string path(dir);
			path += '/';
			path += name;
			include_file = fopen(path.c_str(), "r");
			if (include_file != nullptr) {
				source_path = path;
				break;
			}
		}
	}

	if (!include_file) {
		Uc_location::yyerror("cannot open include file '%s': %s", name, strerror(errno));
		return;
	}
	locstack.push_back(new Uc_location(Uc_location::next_location()));
	bufstack.push_back(YY_CURRENT_BUFFER);
	yyin = include_file;
	// Add file to list of included files.
	inclfiles.insert(name);
	Uc_location::register_source(source_path.c_str(), source_path.c_str());
	// Set location to new file.
	Uc_location::set_cur(source_path.c_str(), 0);
	yy_switch_to_buffer(yy_create_buffer(yyin, YY_BUF_SIZE));
}
