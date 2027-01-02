// license:BSD-3-Clause
// copyright-holders:Christian Brunschen
// Ensoniq ES5510 (ESP): adaptado de MAME (src/devices/cpu/es5510/es5510.cpp, BSD-3-Clause, Christian Brunschen).
#include "dsp_es5510/Es5510.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <cstdio>
#include <type_traits>

namespace asr10
{
namespace
{
    template <typename T> T sext (T val, unsigned bits) { const unsigned s = sizeof (T) * 8 - bits; return (T) ((typename std::make_signed<T>::type) (val << s) >> s); }
    template <typename T> constexpr int BIT (T x, int n) { return (int) ((x >> n) & 1); }
    using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using s64 = int64_t; using u64 = uint64_t; using s32 = int32_t;
    inline int64_t mul_32x32 (int32_t a, int32_t b) { return (int64_t) a * (int64_t) b; }
}
#define ASSERT_LINE 1
#define DOL_ROUND_TOWARDS_ZERO 0

#define VERBOSE_EXEC 0

#define LOG_EXECUTION (1U << 1)

#if VERBOSE_EXEC
static int exec_cc = 0;
#define VERBOSE (LOG_EXECUTION)
#else
#define VERBOSE (0)
#endif
#define LOG(...) do {} while (0)
#define LOGMASKED(...) do {} while (0)

#define LOG_EXEC(...) LOGMASKED(LOG_EXECUTION,  __VA_ARGS__)


constexpr uint8_t FLAG_N = 1 << 7;
constexpr uint8_t FLAG_C = 1 << 6;
constexpr uint8_t FLAG_V = 1 << 5;
constexpr uint8_t FLAG_LT = 1 << 4;
constexpr uint8_t FLAG_Z = 1 << 3;
constexpr uint8_t FLAG_NOT = 1 << 2;

constexpr uint8_t FLAG_MASK = FLAG_N | FLAG_C | FLAG_V | FLAG_LT | FLAG_Z;

constexpr uint8_t setFlag(uint8_t ccr, uint8_t flag)
{
	return ccr | flag;
}

constexpr uint8_t clearFlag(uint8_t ccr, uint8_t flag)
{
	return ccr & ~flag;
}

constexpr uint8_t setFlagTo(uint8_t ccr, uint8_t flag, bool set)
{
	return set ? setFlag(ccr, flag) : clearFlag(ccr, flag);
}

inline static bool isFlagSet(uint8_t ccr, uint8_t flag) {
	return (ccr & flag) != 0;
}

inline int32_t add(int32_t a, int32_t b, uint8_t &flags) {
	int32_t const aSign = a & 0x00800000;
	int32_t const bSign = b & 0x00800000;
	int32_t const result = a + b;
	int32_t const resultSign = result & 0x00800000;
	bool const overflow = (aSign == bSign) && (aSign != resultSign);
	bool const carry = result & 0x01000000;
	bool const negative = resultSign != 0;
	bool const lessThan = (overflow && !negative) || (!overflow && negative);
	flags = setFlagTo(flags, FLAG_C, carry);
	flags = setFlagTo(flags, FLAG_N, negative);
	flags = setFlagTo(flags, FLAG_Z, (result & 0x00ffffff) == 0);
	flags = setFlagTo(flags, FLAG_V, overflow);
	flags = setFlagTo(flags, FLAG_LT, lessThan);
	return result & 0x00ffffff;
}

#if DOL_ROUND_TOWARDS_ZERO

// When writing a 24-bit value to 16-bit DOL, round the value
// towards 0 rather than -infinity.
inline int16_t round_24_to_16(int32_t dol24)
{
	// value is negative and has a non-zero fractional part
	bool const add = BIT(dol24, 23) && ((dol24 & 0xff) != 0);
	return int16_t((dol24 >> 8) + (add ? 1 : 0));
}

#else  // !DOL_ROUND_TOWARDS_ZERO <=> round towards -infinity

// When writing a 24-bit value to 16-bit DOL, shift away the
// low-order 8 bits, rounding towards -infinity.
inline int16_t round_24_to_16(int32_t dol24)
{
	return int16_t(dol24 >> 8);
}

#endif  // DOL_ROUND_TOWARDS_ZERO

inline int32_t saturate(int32_t value, uint8_t &flags, bool negative)
{
	if (isFlagSet(flags, FLAG_V)) {
		flags = setFlagTo(flags, FLAG_N, negative);
		flags = clearFlag(flags, FLAG_Z);
		return negative ? 0x00800000 : 0x007fffff;
	} else {
		return value;
	}
}

constexpr int32_t negate(int32_t value)
{
	return ((value ^ 0x00ffffff) + 1) & 0x00ffffff;
}

inline int32_t asl(int32_t value, int shift, uint8_t &flags)
{
	const int32_t src24 = value & 0x00ffffff;
	const bool carry = BIT(src24, 24 - shift);
	const int64_t shifted = sext(src24, 24) << shift;
	const bool overflow = (shifted > 0x007fffffLL) || (shifted < -0x00800000LL);
	const int32_t result = overflow
		? ((shifted < 0) ? 0x00800000 : 0x007fffff)
		: (int32_t(shifted) & 0x00ffffff);

	flags = setFlagTo(flags, FLAG_C, carry);
	flags = setFlagTo(flags, FLAG_V, overflow);
	flags = setFlagTo(flags, FLAG_N, (result & 0x00800000) != 0);
	flags = setFlagTo(flags, FLAG_Z, (result & 0x00ffffff) == 0);

	return result;
}

// Initialize ESP to mostly zeroed, configured for 64k samples of delay line memory, running (not halted)
Es5510::Es5510()
	: icount(0)
	, halt_asserted(false)
	, pc(0)
	, state(STATE_HALTED)
	, gpr(nullptr)
	, ser0r(0)
	, ser0l(0)
	, ser1r(0)
	, ser1l(0)
	, ser2r(0)
	, ser2l(0)
	, ser3r(0)
	, ser3l(0)
	, machl(0)
	, dil(0)
	, memsiz(0x00ffffff)
	, memmask(0x00000000)
	, memincrement(0x01000000)
	, memshift(24)
	, dlength(0)
	, abase(0)
	, bbase(0)
	, dbase(0)
	, sigreg(0)
	, mulshift(2)
	, ccr(0)
	, cmr(0)
	, dol_count(0)
	, instr(nullptr)
	, dram(nullptr)
	, dol_latch(0)
	, dil_latch(0)
	, dadr_latch(0)
	, gpr_latch(0)
	, instr_latch(0)
	, ram_sel(0)
	, host_control(0)
	, host_serial(0)
{
	dol[0] = dol[1] = 0;
	memset(&alu, 0, sizeof(alu));
	memset(&mulacc, 0, sizeof(mulacc));
	device_start();
	device_reset();
}

typedef Es5510::alu_op_t alu_op_t;
typedef Es5510::op_select_t op_select_t;

static inline std::string REGNAME(uint8_t r) {
	switch (r) {
	case 0xcc: return "DACL";
	case 0xcd: return "DACR";
	case 0xe8: return "PWDACR";
	case 0xe9: return "PWDACL";
	}
	if (r < 234)
		{ char b[16]; std::snprintf (b, sizeof b, "GPR_%02x", r); return b; }
	switch(r) {
	case 234: return "SER0R";
	case 235: return "SER0L";
	case 236: return "SER1R";
	case 237: return "SER1L";
	case 238: return "SER2R";
	case 239: return "SER2L";
	case 240: return "SER3R";
	case 241: return "SER3L";
	case 242: return "MACL";
	case 243: return "MACH";
	case 244: return "DIL/MEMSIZ";
	case 245: return "DLENGTH";
	case 246: return "ABASE";
	case 247: return "BBASE";
	case 248: return "DBASE";
	case 249: return "SIGREG";
	case 250: return "CCR";
	case 251: return "CMR";
	case 252: return "MINUS1";
	case 253: return "MIN";
	case 254: return "MAX";
	case 255: return "ZERO";
	}
	return {};
}

const alu_op_t Es5510::ALU_OPS[16] = {
	{ 2, "ADD" },
	{ 2, "SUB" },
	{ 2, "ADDU" },
	{ 2, "SUBU" },
	{ 2, "CMP" },
	{ 2, "AND" },
	{ 2, "OR" },
	{ 2, "XOR" },
	{ 1, "ABS" },
	{ 1, "MOV" },
	{ 1, "ASL2" },
	{ 1, "ASL8" },
	{ 1, "LS15" },
	{ 1, "DIFF" },
	{ 1, "ASR" },
	{ 0, "END" },
};

// The CMP operation is not affected by being skippable
#define OP_CMP (4)

const op_select_t Es5510::OPERAND_SELECT[16] = {
	{ Es5510::SRC_DST_REG, Es5510::SRC_DST_REG, Es5510::SRC_DST_REG, Es5510::SRC_DST_REG },
	{ Es5510::SRC_DST_REG, Es5510::SRC_DST_REG, Es5510::SRC_DST_REG, Es5510::SRC_DST_DELAY },
	{ Es5510::SRC_DST_REG, Es5510::SRC_DST_REG, Es5510::SRC_DST_REG, Es5510::SRC_DST_BOTH },
	{ Es5510::SRC_DST_REG, Es5510::SRC_DST_REG, Es5510::SRC_DST_DELAY, Es5510::SRC_DST_REG },
	{ Es5510::SRC_DST_REG, Es5510::SRC_DST_REG, Es5510::SRC_DST_DELAY, Es5510::SRC_DST_BOTH },
	{ Es5510::SRC_DST_REG, Es5510::SRC_DST_DELAY, Es5510::SRC_DST_REG, Es5510::SRC_DST_REG },
	{ Es5510::SRC_DST_REG, Es5510::SRC_DST_DELAY, Es5510::SRC_DST_DELAY, Es5510::SRC_DST_REG },
	{ Es5510::SRC_DST_REG, Es5510::SRC_DST_BOTH, Es5510::SRC_DST_REG, Es5510::SRC_DST_REG },
	{ Es5510::SRC_DST_REG, Es5510::SRC_DST_BOTH, Es5510::SRC_DST_DELAY, Es5510::SRC_DST_REG },
	{ Es5510::SRC_DST_DELAY, Es5510::SRC_DST_REG, Es5510::SRC_DST_REG, Es5510::SRC_DST_REG },
	{ Es5510::SRC_DST_DELAY, Es5510::SRC_DST_REG, Es5510::SRC_DST_REG, Es5510::SRC_DST_DELAY },
	{ Es5510::SRC_DST_DELAY, Es5510::SRC_DST_REG, Es5510::SRC_DST_REG, Es5510::SRC_DST_BOTH },
	{ Es5510::SRC_DST_DELAY, Es5510::SRC_DST_REG, Es5510::SRC_DST_DELAY, Es5510::SRC_DST_REG },
	{ Es5510::SRC_DST_DELAY, Es5510::SRC_DST_REG, Es5510::SRC_DST_DELAY, Es5510::SRC_DST_BOTH },
	{ Es5510::SRC_DST_DELAY, Es5510::SRC_DST_BOTH, Es5510::SRC_DST_REG, Es5510::SRC_DST_REG },
	{ Es5510::SRC_DST_DELAY, Es5510::SRC_DST_BOTH, Es5510::SRC_DST_DELAY, Es5510::SRC_DST_REG },
};

const Es5510::ram_control_t Es5510::RAM_CONTROL[8] = {
	{ Es5510::RAM_CYCLE_READ,      Es5510::RAM_CONTROL_DELAY   },
	{ Es5510::RAM_CYCLE_WRITE,     Es5510::RAM_CONTROL_DELAY   },
	{ Es5510::RAM_CYCLE_READ,      Es5510::RAM_CONTROL_TABLE_A },
	{ Es5510::RAM_CYCLE_WRITE,     Es5510::RAM_CONTROL_TABLE_A },
	{ Es5510::RAM_CYCLE_READ,      Es5510::RAM_CONTROL_TABLE_B },
	{ Es5510::RAM_CYCLE_DUMP_FIFO, Es5510::RAM_CONTROL_DELAY   },
	{ Es5510::RAM_CYCLE_READ,      Es5510::RAM_CONTROL_IO      },
	{ Es5510::RAM_CYCLE_WRITE,     Es5510::RAM_CONTROL_IO      },
};


uint8_t Es5510::host_r(uint32_t offset)
{
	//  printf("%06x: DSP read offset %04x (data is %04x)\n",pc(),offset,dsp_ram[offset]);
	switch(offset)
	{
	case 0x00: LOG("ES5510: Host Read GPR latch[2]: %02x\n", (gpr_latch >> 16) & 0xff); return (gpr_latch >> 16) & 0xff;
	case 0x01: LOG("ES5510: Host Read GPR latch[1]: %02x\n", (gpr_latch >>  8) & 0xff); return (gpr_latch >>  8) & 0xff;
	case 0x02: LOG("ES5510: Host Read GPR latch[0]: %02x\n", (gpr_latch >>  0) & 0xff); return (gpr_latch >>  0) & 0xff;

	case 0x03: LOG("ES5510: Host Read INSTR latch[5]: %02x\n", uint8_t((instr_latch >> 40) & 0xff)); return (instr_latch >> 40) & 0xff;
	case 0x04: LOG("ES5510: Host Read INSTR latch[4]: %02x\n", uint8_t((instr_latch >> 32) & 0xff)); return (instr_latch >> 32) & 0xff;
	case 0x05: LOG("ES5510: Host Read INSTR latch[3]: %02x\n", uint8_t((instr_latch >> 24) & 0xff)); return (instr_latch >> 24) & 0xff;
	case 0x06: LOG("ES5510: Host Read INSTR latch[2]: %02x\n", uint8_t((instr_latch >> 16) & 0xff)); return (instr_latch >> 16) & 0xff;
	case 0x07: LOG("ES5510: Host Read INSTR latch[1]: %02x\n", uint8_t((instr_latch >>  8) & 0xff)); return (instr_latch >>  8) & 0xff;
	case 0x08: LOG("ES5510: Host Read INSTR latch[0]: %02x\n", uint8_t((instr_latch >>  0) & 0xff)); return (instr_latch >>  0) & 0xff;

	case 0x09: LOG("ES5510: Host Read DIL latch[2]: %02x\n", (dil_latch >> 16) & 0xff); return (dil_latch >> 16) & 0xff;
	case 0x0a: LOG("ES5510: Host Read DIL latch[1]: %02x\n", (dil_latch >>  8) & 0xff); return (dil_latch >>  8) & 0xff;
	case 0x0b: LOG("ES5510: Host Read DIL latch[0]: %02x\n", 0); return 0;

	case 0x0c: LOG("ES5510: Host Read DOL latch[2]: %02x\n", (dol_latch >> 16) & 0xff); return (dol_latch >> 16) & 0xff;
	case 0x0d: LOG("ES5510: Host Read DOL latch[1]: %02x\n", (dol_latch >>  8) & 0xff); return (dol_latch >>  8) & 0xff;
	case 0x0e: LOG("ES5510: Host Read DOL latch[0]: %02x\n", 0xff); return 0xff;

	case 0x0f: LOG("ES5510: Host Read DADR latch[2]: %02x\n", (dadr_latch >> 16) & 0xff); return (dadr_latch >> 16) & 0xff;
	case 0x10: LOG("ES5510: Host Read DADR latch[1]: %02x\n", (dadr_latch >>  8) & 0xff); return (dadr_latch >>  8) & 0xff;
	case 0x11: LOG("ES5510: Host Read DADR latch[0]: %02x\n", (dadr_latch >>  0) & 0xff); return (dadr_latch >>  0) & 0xff;

	case 0x12: LOG("ES5510: Host Reading Host Control\n"); return 0; // Host Control

	case 0x16: return state == STATE_HALTED ? 0 : pc; // Program Counter (ASR10-Studio: el real; parado = al inicio del programa)
	}

	// default: 0.
	return 0x00;
}

void Es5510::host_w(uint32_t offset, uint8_t data)
{
	switch (offset) {
	case 0x00:
		gpr_latch = (gpr_latch&0x00ffff) | ((data&0xff)<<16);
		LOG("ES5510: Host Write GPR latch[2] = %02x -> %06x (%d)\n", data, gpr_latch, sext(gpr_latch, 24));
		break;
	case 0x01:
		gpr_latch = (gpr_latch&0xff00ff) | ((data&0xff)<< 8);
		LOG("ES5510: Host Write GPR latch[1] = %02x -> %06x (%d)\n", data, gpr_latch, sext(gpr_latch, 24));
		break;
	case 0x02:
		gpr_latch = (gpr_latch&0xffff00) | ((data&0xff)<< 0);
		LOG("ES5510: Host Write GPR latch[0] = %02x -> %06x (%d)\n", data, gpr_latch, sext(gpr_latch, 24));
		break;

		/* 0x03 to 0x08 INSTR Register */
	case 0x03: instr_latch = ((instr_latch & 0x00ffffffffffULL) | (int64_t(data)&0xff)<<40); LOG("ES5510: Host Write INSTR latch[5] = %02x -> %012x\n", data, instr_latch); break;
	case 0x04: instr_latch = ((instr_latch & 0xff00ffffffffULL) | (int64_t(data)&0xff)<<32); LOG("ES5510: Host Write INSTR latch[4] = %02x -> %012x\n", data, instr_latch); break;
	case 0x05: instr_latch = ((instr_latch & 0xffff00ffffffULL) | (int64_t(data)&0xff)<<24); LOG("ES5510: Host Write INSTR latch[3] = %02x -> %012x\n", data, instr_latch); break;
	case 0x06: instr_latch = ((instr_latch & 0xffffff00ffffULL) | (int64_t(data)&0xff)<<16); LOG("ES5510: Host Write INSTR latch[2] = %02x -> %012x\n", data, instr_latch); break;
	case 0x07: instr_latch = ((instr_latch & 0xffffffff00ffULL) | (int64_t(data)&0xff)<< 8); LOG("ES5510: Host Write INSTR latch[1] = %02x -> %012x\n", data, instr_latch); break;
	case 0x08: instr_latch = ((instr_latch & 0xffffffffff00ULL) | (int64_t(data)&0xff)<< 0); LOG("ES5510: Host Write INSTR latch[0] = %02x -> %012x\n", data, instr_latch); break;

		/* 0x09 to 0x0b DIL Register (r/o) */

	case 0x0c:
		dol_latch = (dol_latch&0x00ffff) | ((data&0xff)<<16);
		LOG("ES5510: Host Write DOL latch[2] = %02x -> %06x (%d)\n", data, dol_latch, sext(dol_latch, 24));
		break;
	case 0x0d:
		dol_latch = (dol_latch&0xff00ff) | ((data&0xff)<< 8);
		LOG("ES5510: Host Write DOL latch[1] = %02x -> %06x (%d)\n", data, dol_latch, sext(dol_latch, 24));
		break;
	case 0x0e:
		dol_latch = (dol_latch&0xffff00) | ((data&0xff)<< 0);
		LOG("ES5510: Host Write DOL latch[0] = %02x -> %06x (%d)\n", data, dol_latch, sext(dol_latch, 24));
		break; //TODO: docs says that this always returns 0xff

	case 0x0f:
		dadr_latch = (dadr_latch&0x00ffff) | ((data&0xff)<<16);
		{
			// DADR is left-justified like the GPR offsets, so map it through MEMSIZ the same way program accesses are
			const int32_t address = (int32_t(dadr_latch) & memmask) >> memshift;
			if (ram_sel)
			{
				dil_latch = dram_r(address) << 8;
			}
			else
			{
				dram_w(address, dol_latch >> 8);
			}
		}
		break;

	case 0x10: dadr_latch = (dadr_latch&0xff00ff) | ((data&0xff)<< 8); break;
	case 0x11: dadr_latch = (dadr_latch&0xffff00) | ((data&0xff)<< 0); break;

		/* 0x12 Host Control */
	case 0x12:
		host_control = (host_control & 0x4) | (data & 0x3);
		if (BIT(host_control, 1)) // RAM clear
		{
			// TODO: Timing, MEMSIZ and DLENGTH behavior
			if (state == STATE_HALTED) // only in halted
			{
				for (int i = 0; i < DRAM_SIZE; i++)
					dram[i] = 0;
			}
			host_control &= ~0x2;
		}
		// bit 0 is RAM refresh disable flag
		break;

	case 0x14: ram_sel = data & 0x80; /* bit 6 is i/o select, everything else is undefined */break;

		/* 0x16 Program Counter (test purpose, r/o?) */
		/* 0x17 Internal Refresh counter (test purpose) */
		/* 0x18 Host Serial Control */
	case 0x18:
		LOG("ES5510: Host Write Host Serial control %02x: %s, %s, ser3 %s, ser2 %s, ser1 %s, ser0 %s\n", data,
			data&0x80 ? "Master" : "Slave",
			data&0x40 ? "Sony" : "I2S",
			data & 0x20 ? "Out" : "In",
			data & 0x10 ? "Out" : "In",
			data & 0x08 ? "Out" : "In",
			data & 0x04 ? "Out" : "In");
		host_serial = data;
		break;

		/* 0x1f Halt enable (w) / Frame Counter (r) */
	case 0x1f:
		LOG("ES5510: Host Write Halt Enable %02x; HALT line is %d\n", data, halt_asserted);
		if (halt_asserted) {
			LOG("ES5510: Host Write to Halt Enable while HALT line is asserted: Halting!\n");
			// (ASR10-Studio) el chip para en el END de su programa, no a medias: si se queda a medias sobra un dato en la cola de la memoria de retardo
			// y el efecto siguiente escribe cada linea con el dato de otra (ROOM REVERB, WAH+DIST... se iban a saturacion)
			finishFrame(); rest();
		}
		break;

	case 0x80: /* Read select - GPR + INSTR */
		LOG("ES5510: Host Read INSTR+GPR %02x (%s): %012x %06x (%d)\n", data, REGNAME(data & 0xff), instr[data] & 0xffffffffffffULL, gpr[data] & 0xffffff, gpr[data]);

		/* Check if an INSTR address is selected */
		if (data < 0xa0) {
			instr_latch = instr[data];
		}
		if (data < 0xc0) {
			gpr_latch = gpr[data] & 0xffffff;
		} else if (data >= 0xea) {
			gpr_latch = read_reg(data);
			// (ASR10-Studio) lo que el sistema del ASR-10 espera al verificar (rutina F974FC del ROM): los bits
			// que no existen se leen a uno. DLENGTH/ABASE/BBASE (20 bits): nibble bajo; ser3: byte bajo;
			// SIGREG, CCR y CMR: los bits altos sin uso del byte superior
			if (data >= 0xf5 && data <= 0xf7) gpr_latch |= 0x0f;
			if (data == 0xf0 || data == 0xf1) gpr_latch |= 0xff;
			if (data == 0xf9) gpr_latch |= 0x3f0000;
			if (data == 0xfa) gpr_latch |= 0x070000;
			if (data == 0xfb) gpr_latch |= 0x030000;
		}
		break;

	case 0xa0: /* Write select - GPR */
		LOG("ES5510: Host Write GPR %02x (%s): %06x (%d)\n", data, REGNAME(data&0xff), gpr_latch, sext(gpr_latch, 24));
		write_reg(data, gpr_latch);
		break;

	case 0xc0: /* Write select - INSTR */
#if VERBOSE
		{
			std::ostringstream stream;
			es5510_disassembler::describe(stream, instr_latch, gpr[data] & 0x00ffffff, true);
			LOG("ES5510: Host Write INSTR %02x %012x: %s\n", data, instr_latch & 0xffffffffffffULL, std::move(stream).str());
		}
#endif
		if (data < 0xa0) {
			instr[data] = instr_latch & 0xffffffffffffULL;
		}
		break;

	case 0xe0: /* Write select - GPR + INSTR */
#if VERBOSE
		{
			std::ostringstream stream;
			es5510_disassembler::describe(stream, instr_latch, gpr_latch & 0x00ffffff, true);
			LOG("ES5510: Host Write INSTR+GPR %02x (%s): %012x %06x (%d): %s\n", data, REGNAME(data&0xff), instr_latch, gpr_latch, sext(gpr_latch, 24), std::move(stream).str());
		}
#endif
		if (data < 0xa0) {
			instr[data] = instr_latch;
		}
		write_reg(data, gpr_latch);
		break;
	}
}

int16_t Es5510::ser_r(int offset)
{
	switch(offset)
	{
	case 0: return ser0l;
	case 1: return ser0r;
	case 2: return ser1l;
	case 3: return ser1r;
	case 4: return ser2l;
	case 5: return ser2r;
	case 6: return ser3l;
	case 7: return ser3r;
	}
	return 0;
}

void Es5510::ser_w(int offset, int16_t data)
{
	switch(offset)
	{
	case 0: ser0l = data; break;
	case 1: ser0r = data; break;
	case 2: ser1l = data; break;
	case 3: ser1r = data; break;
	case 4: ser2l = data; break;
	case 5: ser2r = data; break;
	case 6: ser3l = data; break;
	case 7: ser3r = data; break;
	}
}

void Es5510::device_start() {
	gpr = std::make_unique<int32_t[]>(0xc0);     // 24 bits, right justified
	instr = std::make_unique<uint64_t[]>(160);    // 48 bits, right justified
	dram = std::make_unique<int16_t[]>(DRAM_SIZE);   // there are up to 20 address bits (at least 16 expected), left justified within the 24 bits of a gpr or dadr; we preallocate all of it.








}

void Es5510::device_reset() {
	pc = 0x00;
	std::fill(&gpr[0], &gpr[0xc0], 0);
	std::fill(&instr[0], &instr[160], 0);
	std::fill(&dram[0], &dram[DRAM_SIZE], 0);
	state = STATE_RUNNING;
	dil_latch = dol_latch = dadr_latch = gpr_latch = 0;
	instr_latch = uint64_t(0);
	ram_sel = 0;
	host_control = 0x04; // Signal Host Access not OK
	host_serial = 0;
	sigreg = 0;
	mulshift = 2;
	memset(&ram, 0, sizeof(ram_t));
	memset(&ram_p, 0, sizeof(ram_t));
	memset(&ram_pp, 0, sizeof(ram_t));
}











void Es5510::execute_set_input(int linenum, int state) {
	if (linenum == ES5510_HALT) {
		halt_asserted = (state == ASSERT_LINE);
	}
}

void Es5510::execute_run() {
	while (icount > 0) {
		if (state == STATE_HALTED) {
			// Currently halted, sample the HALT line
			if (halt_asserted) {
				// remain halted
				host_control &= ~0x04; // Signal Host Access OK
			} else {
				// start from the beginning at PC 0
				state = STATE_RUNNING;
				host_control |= 0x04; // Signal Host Access not OK
				pc = 0;
			}
		} else {
			// currently running, execute one instruction.
			u8 const instr_pc = pc;


			ram_pp = ram_p;
			ram_p = ram;

			LOG_EXEC("- T0\n");

			// *** T0, clock high
			// --- nothing to do!

			// *** T0, clock low
			// --- Read instruction N
			uint64_t cur_instr = instr[instr_pc];

			// --- RAM cycle N-2 (if a Read cycle): data read from bus is stored in DIL
			if (ram_pp.cycle != RAM_CYCLE_WRITE) {
				if (ram_pp.io) { // read from I/O and store into DIL
					dil = 0; // read_io(ram_pp.address);
				} else { // read from DRAM and store into DIL
					dil = dram_r(ram_pp.address);
					LOG_EXEC("  . RAM: read %x (%d) from address %x\n", dil, sext(dil, 16), ram_pp.address);
				}
			}

			// --- start of RAM cycle N
			ram_control_t ramControl = RAM_CONTROL[((cur_instr >> 3) & 0x07)];
			ram.cycle = ramControl.cycle;
			ram.io = ramControl.access == RAM_CONTROL_IO;

			// --- RAM cycle N: read offset N
			int32_t offset = gpr[instr_pc];
			switch(ramControl.access) {
			case RAM_CONTROL_DELAY:
				ram.address = (((dbase + offset) % (dlength + memincrement)) & memmask) >> memshift;
				LOG_EXEC(". Ram Control: Delay, base=%x, offset=%x, length=%x => address=%x\n", dbase >> memshift, offset >> memshift, (dlength + memincrement) >> memshift, ram.address);
				break;
			case RAM_CONTROL_TABLE_A:
				ram.address = ((abase + offset) & memmask) >> memshift;
				LOG_EXEC(". Ram Control: table A = %x, offset=%x => address=%x\n", abase >> memshift, offset >> memshift, ram.address);
				break;
			case RAM_CONTROL_TABLE_B:
				ram.address = ((bbase + offset) & memmask) >> memshift;
				LOG_EXEC(". Ram Control: table B = %x, offset=%x => address=%x\n", bbase >> memshift, offset >> memshift, ram.address);
				break;
			case RAM_CONTROL_IO:
				ram.address = offset & 0x00fffff0; // mask off the low 4 bits
				LOG_EXEC(". Ram Control: I/O at address=%x\n", ram.address);
				break;
			}

			// *** T1, clock high
			// --- Decode instruction N;
			//     we will do this both here and in stages as the different parts of the instruction complete & recommence.

			LOG_EXEC("- T1.1\n");

			uint8_t operandSelect = (uint8_t)((cur_instr >> 8) & 0x0f);
			const op_select_t &opSelect = OPERAND_SELECT[operandSelect];
			bool skip;
			bool skippable = (cur_instr & (0x01 << 7)) != 0; // aka the 'SKIP' bit in the instruction word
			if (skippable) {
				bool skipConditionSatisfied = (ccr & cmr & FLAG_MASK) != 0;
				if (isFlagSet(cmr, FLAG_NOT)) {
					skipConditionSatisfied = !skipConditionSatisfied;
				}
				skip = skipConditionSatisfied;
				LOG_EXEC(". skippable: %x vs %x => skippable = %d\n", ccr, cmr, skip);
			} else {
				skip = false;
			}

			// --- Write Multiplier result N-1
			LOG_EXEC(". write mulacc:\n");
			if (mulacc.write_result) {
				mulacc.product = mul_32x32(sext(mulacc.cValue, 24), sext(mulacc.dValue, 24)) << mulshift;
				if (mulacc.accumulate) {
					mulacc.result = mulacc.product + machl;
				} else {
					mulacc.result = mulacc.product;
				}

				if (mulacc.result < -(s64(1) << 47) || mulacc.result >= (s64(1) << 47)) {
					mac_overflow = true;
				} else {
					mac_overflow = false;
				}
				if (mulacc.cValue || mulacc.dValue || (mulacc.accumulate && machl)) {
					LOG_EXEC(". mulacc: %x (%d) * %x (%d) << %d", (mulacc.cValue & 0x00ffffff), sext(mulacc.cValue, 24), (mulacc.dValue & 0x00ffffff), sext(mulacc.dValue, 24), mulshift);
					if (mulacc.accumulate) LOG_EXEC(" + %llx (%lld) ", machl, machl);
					LOG_EXEC(" = %llx (%lld)", mulacc.result, mulacc.result);
					if (mac_overflow) {
						LOG_EXEC(" overflow!\n");
					} else {
						LOG_EXEC("\n");
					}
				}
				machl = mulacc.result;
				int32_t tmp = mac_overflow ? (machl < 0 ? 0x00800000 : 0x007fffff) : (mulacc.result & 0x0000ffffff000000ULL) >> 24;
				if (mulacc.dst & SRC_DST_REG) {
					write_reg(mulacc.cReg, tmp);
				}
				if (mulacc.dst & SRC_DST_DELAY) {
					write_to_dol(tmp);
				}
			}

			// *** T1, clock low

			LOG_EXEC("- T1.0\n");

			// --- Start of multiplier cycle N
			LOG_EXEC(". start mulacc:\n");
			mulacc.cReg = (uint8_t)((cur_instr >> 32) & 0xff);
			mulacc.dReg = (uint8_t)((cur_instr >> 40) & 0xff);
			mulacc.src = opSelect.mac_src;
			mulacc.dst = opSelect.mac_dst;
			mulacc.accumulate = ((cur_instr >> 6) & 0x01) != 0;
			mulacc.write_result = !skip;

			// --- Read Multiplier Operands N
			if (mulacc.src == SRC_DST_REG) {
				mulacc.cValue = read_reg(mulacc.cReg);
			} else { // must be SRC_DST_DELAY
				uint32_t dil24 = dil << 8;
				LOG_EXEC("  . reading %x (%d) [of %x (%d)] from dil\n", dil24, sext(dil24, 24), dil, sext(dil, 16));
				mulacc.cValue = dil24;
			}
			mulacc.dValue = read_reg(mulacc.dReg);

			// *** T2, clock high

			LOG_EXEC("- T2.1\n");

			// --- Write ALU Result N-1
			LOG_EXEC(". write ALU:\n");
			if (alu.write_result) {
				uint8_t flags = ccr;
				alu.result = alu_operation(alu.op, alu.aValue, alu.bValue, flags);
				if (alu.op != OP_CMP) {
					if (alu.dst & SRC_DST_REG) {
						write_reg(alu.aReg, alu.result);
					}
					if (alu.dst & SRC_DST_DELAY) {
						write_to_dol(alu.result);
					}
				}
				if (alu.update_ccr) {
					ccr = flags;
				}
			}

			// *** T2, clock low

			LOG_EXEC("- T2.0\n");

			// --- Start of ALU cycle N
			LOG_EXEC(". start ALU:\n");
			alu.aReg = (cur_instr >> 16) & 0xff;
			alu.bReg = (cur_instr >> 24) & 0xff;
			alu.op = (cur_instr >> 12) & 0x0f;
			alu.src = opSelect.alu_src;
			alu.dst = opSelect.alu_dst;
			alu.write_result = !skip || (alu.op == OP_CMP);
			alu.update_ccr = !skippable || (alu.op == OP_CMP);

			if (alu.op == 0xf) {
				alu_operation_end();
			} else {
				// --- Read ALU Operands N
				alu_op_t aluOp = ALU_OPS[alu.op];
				if (aluOp.operands == 1) {
					if (alu.src == SRC_DST_REG) {
						alu.bValue = read_reg(alu.bReg);
					} else { // must be SRC_DST_DELAY
						alu.bValue = dil << 8;
						LOG_EXEC("  . reading %x (%d) [of %x (%d)] from dil\n", alu.bValue, sext(alu.bValue, 24), dil, sext(dil, 16));
					}
				} else {
					if (alu.src == SRC_DST_REG) {
						alu.aValue = read_reg(alu.aReg);
					} else { // must be SRC_DST_DELAY
						alu.aValue = dil << 8;
						LOG_EXEC("  . reading %x (%d) [of %x (%d)] from dil\n", alu.aValue, sext(alu.aValue, 24), dil, sext(dil, 16));
					}
					alu.bValue = read_reg(alu.bReg);
				}
			}


			// --- RAM cycle N-1
			if (ram_p.cycle != RAM_CYCLE_READ) {
				if (ram_p.cycle == RAM_CYCLE_WRITE) {
					// If this is a write cycle, write the frontmost DOL value to RAM or I/O
					if (ram_p.io) {
						// TODO: implement i/o writing.
						// write_io(ram_p.address, dol[0]]);
						LOG_EXEC("  . RAM: writing %x (%d) to I/O address %x\n", dol[0], sext(dol[0], 16), ram_p.address);
					} else {
						dram_w(ram_p.address, dol[0]);
						LOG_EXEC("  . RAM: writing %x (%d) to address %x\n", dol[0], sext(dol[0], 16), ram_p.address);
					}
				}
				// If this is a Write or Dump cycle, eject the frontmost DOL value.
				LOG_EXEC("  . ejecting from DOL: [ ");
				if (dol_count >= 1) LOG_EXEC("{ %x (%d) }", dol[0], sext(dol[0], 16));
				if (dol_count == 2) LOG_EXEC(", { %x (%d) }", dol[1], sext(dol[1], 16));
				LOG_EXEC(" ] -> [ ");

				dol[0] = dol[1];
				if (dol_count > 0) {
					--dol_count;
				}

				if (dol_count >= 1) LOG_EXEC("{ %x (%d) }", dol[0], sext(dol[0], 16));
				if (dol_count == 2) LOG_EXEC(", { %x (%d) }", dol[1], sext(dol[1], 16));
				LOG_EXEC(" ]\n");
			}

			++pc;
			// (ASR10-Studio) el chip tiene 160 instrucciones: si el programa no trae END se cierra el ciclo aqui
			if (pc >= 160) alu_operation_end();
		}
		--icount;
	}
}



#if VERBOSE_EXEC
#define RETURN_GPR(r, x) do { int32_t v = (x); LOG_EXEC("  . reading %x (%d) from gpr_%02x\n", v, sext(v, 24), r); return v; } while(0)
#define RETURN(r, x) do { int32_t v = (x); LOG_EXEC("  . reading %x (%d) from " #r "\n", v, sext(v, 24)); return v; } while(0)
#define RETURN16(r, x) do { int16_t vv = (x); int32_t v = vv << 8; LOG_EXEC("  . reading %x (%d) as %x (%d) from " #r "\n", vv, vv, v, sext(v, 24)); return v; } while(0)
#else
#define RETURN_GPR(r, x) return x
#define RETURN(r, x) return x
#define RETURN16(r, x) return (x) << 8
#endif

int32_t Es5510::read_reg(uint8_t reg)
{
	if (reg < 0xc0) {
		RETURN_GPR(reg, gpr[reg]);
	} else {
		switch(reg)
		{
		case 234: RETURN16(ser0r, ser0r);
		case 235: RETURN16(ser0l, ser0l);
		case 236: RETURN16(ser1r, ser1r);
		case 237: RETURN16(ser1l, ser1l);
		case 238: RETURN16(ser2r, ser2r);
		case 239: RETURN16(ser2l, ser2l);
		case 240: RETURN16(ser3r, ser3r);
		case 241: RETURN16(ser3l, ser3l);
		case 242: RETURN(macl, mac_overflow ? (machl < 0 ? 0x00000000 : 0x00ffffff) : (machl >>  0) & 0x00ffffff);
		case 243: RETURN(mach, mac_overflow ? (machl < 0 ? 0x00800000 : 0x007fffff) : (machl >> 24) & 0x00ffffff);
		case 244: RETURN16(dil, dil); // DIL when reading
		case 245: RETURN(dlength, dlength);
		case 246: RETURN(abase, abase);
		case 247: RETURN(bbase, bbase);
		case 248: RETURN(dbase, dbase);
		case 249: RETURN(sigreg, sigreg);
		case 250: RETURN(ccr, ccr << 16);
		case 251: RETURN(cmr, cmr << 16);
		case 252: RETURN(minus_one, 0x00ffffff);
		case 253: RETURN(min, 0x00800000);
		case 254: RETURN(max, 0x007fffff);
		case 255: RETURN(zero, 0);
		default:
			// unknown SPR
			RETURN(unknown, 0);
		}
	}
}

void Es5510::run_once()
{
	// turn HALT off
	set_HALT(false);

	// run for one instruction
	icount = 1;
	execute_run();

	// turn HALT on again
	set_HALT(true);

	// run ESP to the end of its program, a few instructions at a time
	for (int guard = 0; state != STATE_HALTED && guard < 200; ++guard) {
		icount = 1;
		execute_run();
	}
	if (state != STATE_HALTED) { state = STATE_HALTED; pc = 0; }   // (ASR10-Studio) nunca se queda colgado
}

Es5510::Program Es5510::program() const
{
	Program p {}; for (int i = 0; i < 160; ++i) p.instr[i] = instr[i] & 0xffffffffffffULL;
	for (int i = 0; i < 0xc0; ++i) p.gpr[i] = gpr[i] & 0xffffff;
	p.shift = memshift; p.dlength = dlength; p.abase = abase; p.bbase = bbase; p.sigreg = sigreg; p.ccr = uint8_t (ccr); p.cmr = uint8_t (cmr); p.gprLatch = gpr_latch; p.dilLatch = dil_latch; p.dolLatch = dol_latch; p.dadrLatch = dadr_latch; p.ramSel = ram_sel; p.instrLatch = instr_latch; return p;
}

void Es5510::program (const Program& p)
{
	device_reset(); for (int i = 0; i < 160; ++i) instr[i] = p.instr[i];
	for (int i = 0; i < 0xc0; ++i) gpr[i] = p.gpr[i] & 0xffffff;
	const int s = p.shift < 0 ? 0 : p.shift > 23 ? 23 : p.shift; write_reg (244, (1 << s) - 1); dlength = p.dlength; abase = p.abase; bbase = p.bbase; dbase = 0; sigreg = p.sigreg; mulshift = BIT (sigreg, 22) ? 1 : 2; ccr = int8_t (p.ccr); cmr = int8_t (p.cmr);
	machl = 0; mac_overflow = false; dil = 0; gpr_latch = p.gprLatch; dil_latch = p.dilLatch; dol_latch = p.dolLatch; dadr_latch = p.dadrLatch; ram_sel = p.ramSel; instr_latch = p.instrLatch; rest(); ser0r = ser0l = ser1r = ser1l = ser2r = ser2l = ser3r = ser3l = 0; pc = 0; state = STATE_HALTED; halt_asserted = true;
	const uint32_t used = s >= 4 ? (1u << (24 - s)) : DRAM_SIZE; for (uint32_t i = 0; i < used && i < DRAM_SIZE; ++i) dram[i] = 0;
}

void Es5510::rest()
{
	state = STATE_HALTED; pc = 0; host_control &= ~0x04; dol_count = 0; dol[0] = dol[1] = 0; mac_overflow = false; machl = 0;
	memset (&ram, 0, sizeof (ram_t)); memset (&ram_p, 0, sizeof (ram_t)); memset (&ram_pp, 0, sizeof (ram_t)); alu.write_result = false; mulacc.write_result = false;
}

void Es5510::startFrame()
{
	set_HALT(false);
	icount = 1;
	execute_run();
	set_HALT(true);
}

int Es5510::stepFrame(int n)
{
	int done = 0;
	for (; done < n && state != STATE_HALTED; ++done) {
		icount = 1;
		execute_run();
	}
	return done;
}

void Es5510::finishFrame()
{
	for (int guard = 0; state != STATE_HALTED && guard < 200; ++guard) {
		icount = 1;
		execute_run();
	}
	if (state != STATE_HALTED) { state = STATE_HALTED; pc = 0; }
}

int8_t countLowOnes(int32_t x) {
	int8_t n = 0;
	while ((x & 1) == 1) {
		++n;
		x >>= 1;
	}
	return n;
}

#define WRITE_REG(r, x) do { r = (x); LOG_EXEC("  . writing %x (%d) to " #r "\n", r, sext(r, 24)); } while(0)
#define WRITE_REG16(r, x) do { r = (((x) >> 8) & 0xffff); LOG_EXEC("  . writing %x (%d) as %x (%d) to " #r "\n", (x), sext((x), 24), r, r); } while(0)

void Es5510::write_reg(uint8_t reg, int32_t value)
{
	int64_t old;
	value &= 0x00ffffff;
	if (reg < 0xc0) {
		LOG_EXEC("  . writing %x (%d) to gpr_%02x\n", value, sext(value, 24), reg);
		gpr[reg] = value;
	} else {
		switch(reg)
		{
		case 234: WRITE_REG16(ser0r, value);
			break;
		case 235: WRITE_REG16(ser0l, value);
			break;
		case 236: WRITE_REG16(ser1r, value);
			break;
		case 237: WRITE_REG16(ser1l, value);
			break;
		case 238: WRITE_REG16(ser2r, value);
			break;
		case 239: WRITE_REG16(ser2l, value);
			break;
		case 240: WRITE_REG16(ser3r, value);
			break;
		case 241: WRITE_REG16(ser3l, value);
			break;
		case 242: /* macl */ {
			old = machl;
			int64_t masked = machl & (s64(0x00ffffffU) << 24);
			int64_t shifted = (int64_t)(value & 0x00ffffff) << 0;
			machl = sext(masked | shifted, 48);
			LOG_EXEC("  . writing machl: l -> %06x => %llx -> %llx\n", value, old, machl);
			break;
		}
		case 243: /* mach */ {
			old = machl;
			int64_t masked = machl & (s64(0x00ffffffU) << 0);
			int64_t shifted = (int64_t)(value & 0x00ffffff) << 24;
			machl = sext(masked | shifted, 48);
			mac_overflow = false;
			LOG_EXEC("  . writing machl: h -> %06x => %llx -> %llx\n", value, old, machl);
			break;
		}
		case 244: /* MEMSIZ when writing */
			memshift = countLowOnes(value);
			memsiz = 0x00ffffff >> (24 - memshift);
			memmask = 0x00ffffff & ~memsiz;
			memincrement = 1 << memshift;
			dbase &= memmask;
			LOG_EXEC("  . writing %x (%d) to memsiz => memsiz=%x, shift=%d, mask=%x, increment=%x\n", value, sext(value, 24), memsiz, memshift, memmask, memincrement);
			break;
		case 245: WRITE_REG(dlength, value);
			break;
		case 246: WRITE_REG(abase, value);
			break;
		case 247: WRITE_REG(bbase, value);
			break;
		case 248: WRITE_REG(dbase, value);
			break;
		case 249:
			WRITE_REG(sigreg, value);
			mulshift = BIT(sigreg, 22) ? 1 : 2;
			break;
		case 250: WRITE_REG(ccr, (value >> 16) & FLAG_MASK);
			break;
		case 251: WRITE_REG(cmr, (value >> 16) & (FLAG_MASK | FLAG_NOT));
			break;
		case 252: LOG_EXEC(". not writing %x (%d) to minus_one\n", value, sext(value, 24)); // no-op
			break;
		case 253: LOG_EXEC(". not writing %x (%d) to min\n", value, sext(value, 24)); // no-op
			break;
		case 254: LOG_EXEC(". not writing %x (%d) to max\n", value, sext(value, 24)); // no-op
			break;
		case 255: LOG_EXEC(". not writing %x (%d) to zero\n", value, sext(value, 24)); // no-op
			break;
		default: // unknown register
			break;
		}
	}
}

void Es5510::write_to_dol(int32_t value) {
	uint16_t dol16 = round_24_to_16(value);
	LOG_EXEC(". writing %x (%d) [of %x (%d)] to DOL: [ ", dol16, sext(dol16, 16), value, sext(value, 24));
	if (dol_count >= 1) LOG_EXEC("{ %x (%d) }", dol[0], sext(dol[0], 16));
	if (dol_count == 2) LOG_EXEC(", { %x (%d) }", dol[1], sext(dol[1], 16));
	LOG_EXEC(" ] -> [ ");

	if (dol_count >= 2) {
		dol[0] = dol[1];
		dol[1] = dol16;
	} else {
		dol[dol_count++] = dol16;
	}

	LOG_EXEC("{%x (%d)}", dol[0], sext(dol[0], 16));
	if (dol_count == 2) LOG_EXEC(", {%x (%d)}", dol[1], sext(dol[1], 16));
	LOG_EXEC(" ]\n");
}

void Es5510::alu_operation_end() {
	// Handle the END instruction separately
	LOG_EXEC("ES5510: END\n");
	// sample the HALT line
	if (halt_asserted) {
		// halt
		state = STATE_HALTED;
		host_control &= ~0x04; // Signal Host Access OK
	}
	// update the delay line base pointer
	dbase -= memincrement;
	if (dbase < 0) {
		dbase = dlength;
	}
	// Possibly reset the PC
	if (state == STATE_RUNNING) {
		pc = 0;
	}

#if VERBOSE_EXEC
	// update the verbose-execution counter.
	exec_cc = (exec_cc + 1) % 30000;
#endif
}

int32_t Es5510::alu_operation(uint8_t op, int32_t a, int32_t b, uint8_t &flags) {
	int32_t tmp;
	switch(op) {
	case 0x0: // ADD
		tmp = add(a, b, flags);
		return saturate(tmp, flags, (a & 0x00800000) != 0);

	case 0x1: // SUB
		tmp = add(a, negate(b), flags);
		return saturate(tmp, flags, (a & 0x00800000) != 0);

	case 0x2: // ADDU
		return add(a, b, flags);

	case 0x3: // SUBU
		return add(a, negate(b), flags);

	case 0x4: // CMP
		// perform the subtraction, only for its effect on the flags
		add(a, negate(b), flags);
		return a;

	case 0x5: // AND
		a &= b;
		flags = setFlagTo(flags, FLAG_N, (a & 0x00800000) != 0);
		flags = setFlagTo(flags, FLAG_Z, a == 0);
		return a;

	case 0x6: // OR
		a |= b;
		flags = setFlagTo(flags, FLAG_N, (a & 0x00800000) != 0);
		flags = setFlagTo(flags, FLAG_Z, a == 0);
		return a;

	case 0x7: // XOR
		a ^= b;
		flags = setFlagTo(flags, FLAG_N, (a & 0x00800000) != 0);
		flags = setFlagTo(flags, FLAG_Z, a == 0);
		return a;

	case 0x8: // ABS
	{
		flags = clearFlag(flags, FLAG_N);
		bool isNegative = (b & 0x00800000) != 0;
		flags = setFlagTo(flags, FLAG_C, isNegative);
		// Note: the absolute value is calculated by one's complement!
		int32_t result = isNegative ? (0x00ffffff ^ b) : b;
		flags = setFlagTo(flags, FLAG_Z, (result & 0x00ffffff) == 0);
		return result;
	}

	case 0x9: // MOV
		return b;

	case 0xa: // ASL2
		return asl(b, 2, flags);

	case 0xb: // ASL8
		return asl(b, 8, flags);

	case 0xc: // LS15
		flags = clearFlag(flags, FLAG_N);
		flags = setFlagTo(flags, FLAG_C, (b & 0x00800000) != 0);
		return (b << 15) & 0x007fffff;

	case 0xd: // DIFF
		return add(0x007fffff, negate(b), flags);

	case 0xe: // ASR
		flags = setFlagTo(flags, FLAG_N, (b & 0x00800000) != 0);
		flags = setFlagTo(flags, FLAG_C, (b & 1) != 0);
		return (b >> 1) | (b & 0x00800000);

	case 0xf: // END - handled separately in alu_operation_end()
	default:
		return 0;
	}
}

}
