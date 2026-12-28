// license:BSD-3-Clause
// copyright-holders:Patrick Mackinlay
#include "Ns32016.h"
#include <algorithm>
#include <cmath>
#include <bit>
namespace ns32
{
enum psr_mask : u16
{
	// accessible in user mode
	PSR_C   = 0x0001, // carry/borrow condition
	PSR_T   = 0x0002, // trace trap enable
	PSR_L   = 0x0004, // less than condition
					  // unused
	PSR_V   = 0x0010, // (32532 only) enable overflow trap
	PSR_F   = 0x0020, // general condition
	PSR_Z   = 0x0040, // zero condition
	PSR_N   = 0x0080, // negative condition

	// accessible in supervisor mode
	PSR_U   = 0x0100, // user mode
	PSR_S   = 0x0200, // stack pointer select
	PSR_P   = 0x0400, // prevent multiple trace trap
	PSR_I   = 0x0800, // interrupt enable
					  // unused
					  // unused
					  // unused
					  // unused
};

enum cfg_mask : u32
{
	CFG_I   = 0x0001, // vectored interrupts
	CFG_F   = 0x0002, // fpu present
	CFG_M   = 0x0004, // mmu present
	CFG_C   = 0x0008, // custom coprocessor present
	CFG_FF  = 0x0010, // (32332 only) fast fpu protocol
	CFG_FM  = 0x0020, // (32332 only) fast mmu protocol
	CFG_FC  = 0x0040, // (32332 only) fast custom coprocessor protocol
	CFG_P   = 0x0080, // (32332 only) page size >= 4kb
	CFG_DE  = 0x0100, // (32532 only) direct exception mode enable
	CFG_DC  = 0x0200, // (32532 only) data cache enable
	CFG_LDC = 0x0400, // (32532 only) lock data cache
	CFG_IC  = 0x0800, // (32532 only) instruction cache enable
	CFG_LIC = 0x1000, // (32532 only) lock instruction cache
	CFG_PF  = 0x2000, // (32532 only) pipelined floating-point execution
};

enum exception_type : unsigned
{
	NVI   =  0, // non-vectored interrupt
	NMI   =  1, // non-maskable interrupt
	ABT   =  2, // abort
	SLV   =  3, // slave processor
	ILL   =  4, // illegal operation
	SVC   =  5, // supervisor call
	DVZ   =  6, // integer divide by zero
	FLG   =  7, // flag instruction
	BPT   =  8, // breakpoint instruction
	TRC   =  9, // instruction trace
	UND   = 10, // undefined opcode
	BER   = 11, // (32332 only) bus error
	RBE   = 11, // (32532 only) restartable bus error
	NBE   = 12, // (32532 only) non-restartable bus error
	OVF   = 13, // (32532 only) integer overflow trap
	DBG   = 14, // (32532 only) debug trap
};

struct ns32000_abort {};
struct ns32000_delay {};

static constexpr u32 size_mask[] = { 0x0000'00ffU, 0x0000'ffffU, 0x0000'0000U, 0xffff'ffffU };
;
template <typename T> static constexpr T BIT (T x, unsigned n) { return (x >> n) & T (1); } template <typename T> static constexpr T BIT (T x, unsigned n, unsigned w) { return (x >> n) & ((T (1) << w) - 1); }
namespace util { static s32 sext (u32 v, unsigned w) { return (s32) (v << (32 - w)) >> (32 - w); } }
enum { NS32016 = 1, NS32332, NS32532 }; static constexpr int type() { return NS32016; } struct ns32000_slave_interface { enum : u16 { SLAVE_Q = 1, SLAVE_L = 4, SLAVE_F = 0x20, SLAVE_Z = 0x40, SLAVE_N = 0x80, SLAVE_TS = 0x8000 }; enum : u8 { FORMAT_9 = 0x3e, FORMAT_11 = 0xbe, FORMAT_12 = 0xfe, FORMAT_14 = 0x1e }; };
[[maybe_unused]] static u64 mulu_32x32 (u32 a, u32 b) { return (u64) a * b; }
static void stopped (const char*, u32) {}
static u16 swapendian_int16 (u16 v) { return (u16) (v >> 8 | v << 8); } static u32 swapendian_int32 (u32 v) { return v >> 24 | (v >> 8 & 0xff00) | (v << 8 & 0xff0000) | v << 24; } static u64 swapendian_int64 (u64 v) { return (u64) swapendian_int32 ((u32) v) << 32 | swapendian_int32 ((u32) (v >> 32)); }
void Ns32016::reset() { m_pc = 0; m_psr = 0; m_cfg = 0; m_nmi_line = m_int_line = m_wait = m_sequential = false; }
template <typename T> T Ns32016::mem_read (unsigned, u32 a, bool, bool)
{
    a &= m_address_mask; if (u8* p = page[a >> 16]; p != nullptr && (a & 0xffff) + sizeof (T) <= 0x10000) { T v; std::memcpy (&v, p + (a & 0xffff), sizeof (T)); return v; } u64 v = 0; for (unsigned i = 0; i < sizeof (T); ++i) { const u32 b = (a + i) & m_address_mask; const u8* p = page[b >> 16]; v |= (u64) (p != nullptr ? p[b & 0xffff] : read8 (b)) << (8 * i); } return (T) v;
}
template <typename T> void Ns32016::mem_write (unsigned, u32 a, u64 d, bool)
{
    a &= m_address_mask; if (u8* p = page[a >> 16]; p != nullptr && writable[a >> 16] && (a & 0xffff) + sizeof (T) <= 0x10000) { const T v = (T) d; std::memcpy (p + (a & 0xffff), &v, sizeof (T)); return; } for (unsigned i = 0; i < sizeof (T); ++i) { const u32 b = (a + i) & m_address_mask; u8* p = page[b >> 16]; if (p != nullptr) { if (writable[b >> 16]) p[b & 0xffff] = (u8) (d >> (8 * i)); } else write8 (b, (u8) (d >> (8 * i))); }
}
template <typename T> T Ns32016::fetch(unsigned &bytes)
{
	T const data = mem_read<T>(m_sequential ? ns32000::ST_SIF : ns32000::ST_NIF, m_pc + bytes, false, bytes == 0);

	bytes += sizeof(T);
	m_sequential = true;

	return data;
}

s32 Ns32016::displacement(unsigned &bytes)
{
	u32 const byte0 = fetch<u8>(bytes);
	if (BIT(byte0, 7))
	{
		if (BIT(byte0, 6))
		{
			// double word displacement
			u32 const byte1 = fetch<u8>(bytes);
			u32 const byte2 = fetch<u8>(bytes);
			u32 const byte3 = fetch<u8>(bytes);

			return util::sext((byte0 << 24) | (byte1 << 16) | (byte2 << 8) | byte3, 30);
		}
		else
		{
			// word displacement
			u8 const byte1 = fetch<u8>(bytes);

			return util::sext((byte0 << 8) | byte1, 14);
		}
	}
	else
		// byte displacement
		return util::sext(byte0, 7);
}

void Ns32016::decode(addr_mode *mode, unsigned &bytes)
{
	bool scaled[] = { false, false };

	// scaled mode
	for (unsigned i = 0; i < 2; i++)
	{
		if (mode[i].gen > 0x1b)
		{
			u8 const index = fetch<u8>(bytes);

			mode[i].disp = m_r[index & 7] << (mode[i].gen & 3);

			static const unsigned tea[] = { 5, 7, 8, 10 };
			mode[i].tea = tea[mode[i].gen & 3];

			mode[i].gen = index >> 3;
			scaled[i] = true;
		}
	}

	// base mode
	for (unsigned i = 0; i < 2; i++)
	{
		switch (mode[i].gen)
		{
		case 0x00: case 0x01: case 0x02: case 0x03:
		case 0x04: case 0x05: case 0x06: case 0x07:
			// register
			if (scaled[i])
			{
				mode[i].base = m_r[mode[i].gen];
				mode[i].type = MEM;
				mode[i].tea += 5;
			}
			else
			{
				mode[i].type = REG;
				mode[i].tea += 2;
			}
			break;
		case 0x08: case 0x09: case 0x0a: case 0x0b:
		case 0x0c: case 0x0d: case 0x0e: case 0x0f:
			// register relative
			mode[i].base = m_r[mode[i].gen & 7] + displacement(bytes);
			mode[i].type = MEM;
			mode[i].tea += 5;
			break;
		case 0x10:
			// frame memory relative disp2(disp1(FP))
			mode[i].base = m_fp + displacement(bytes);
			mode[i].disp += displacement(bytes);
			mode[i].type = REL;
			mode[i].tea += 7 + top(SIZE_D, mode[i].base);
			break;
		case 0x11:
			// stack memory relative disp2(disp1(SP))
			mode[i].base = SP() + displacement(bytes);
			mode[i].disp += displacement(bytes);
			mode[i].type = REL;
			mode[i].tea += 7 + top(SIZE_D, mode[i].base);
			break;
		case 0x12:
			// static memory relative disp2(disp1(SB))
			mode[i].base = m_sb + displacement(bytes);
			mode[i].disp += displacement(bytes);
			mode[i].type = REL;
			mode[i].tea += 7 + top(SIZE_D, mode[i].base);
			break;
		case 0x13:
			// reserved
			break;
		case 0x14:
			// immediate
			switch (mode[i].size)
			{
			case SIZE_B: mode[i].imm = fetch<u8>(bytes); break;
			case SIZE_W: mode[i].imm = swapendian_int16(fetch<u16>(bytes)); break;
			case SIZE_D: mode[i].imm = swapendian_int32(fetch<u32>(bytes)); break;
			case SIZE_Q: mode[i].imm = swapendian_int64(fetch<u64>(bytes)); break;
			}
			mode[i].type = IMM;
			mode[i].tea += 4;
			break;
		case 0x15:
			// absolute @disp
			mode[i].base = displacement(bytes);
			mode[i].type = MEM;
			mode[i].tea += 4;
			break;
		case 0x16:
			// external EXT(disp1) + disp2
			mode[i].base = displacement(bytes) * 4;
			mode[i].disp += displacement(bytes);
			mode[i].type = EXT;
			mode[i].tea += 11 + top(SIZE_D, m_mod) + top(SIZE_D, mode[i].base);
			break;
		case 0x17:
			// top of stack TOS
			mode[i].base = SP();
			mode[i].type = scaled[i] ? MEM : TOS;
			if (!scaled[i])
			{
				if (mode[i].access == WRITE)
					mode[i].tea += 4;
				else if (mode[i].access == READ)
					mode[i].tea += 2;
				else
					mode[i].tea += 3;
			}
			else
				mode[i].tea += 4;
			break;
		case 0x18:
			// frame memory disp(FP)
			mode[i].base = m_fp + displacement(bytes);
			mode[i].type = MEM;
			mode[i].tea += 5;
			break;
		case 0x19:
			// stack memory disp(SP)
			mode[i].base = SP() + displacement(bytes);
			mode[i].type = MEM;
			mode[i].tea += 5;
			break;
		case 0x1a:
			// static memory disp(SB)
			mode[i].base = m_sb + displacement(bytes);
			mode[i].type = MEM;
			mode[i].tea += 5;
			break;
		case 0x1b:
			// program memory *+disp
			mode[i].base = m_pc + displacement(bytes);
			mode[i].type = MEM;
			mode[i].tea += 5;
			break;
		}
	}
}
u32 &Ns32016::SP()
{
	return SP(m_psr & PSR_S);
}

u32 &Ns32016::SP(bool user)
{
	return user ? m_sp1 : m_sp0;
}

u32 Ns32016::ea(addr_mode const mode)
{
	u32 base;

	switch (mode.type)
	{
	case REG:
		base = m_r[mode.gen];
		break;

	case REL:
		base = mem_read<u32>(ns32000::ST_EAR, mode.base);
		break;

	case EXT:
		base = mem_read<u32>(ns32000::ST_EAR, m_mod + 4);
		base = mem_read<u32>(ns32000::ST_EAR, base + mode.base);
		break;

	default:
		base = mode.base;
		break;
	}

	return base + mode.disp;
}

u64 Ns32016::gen_read(addr_mode mode)
{
	if (mode.type == IMM)
		return mode.imm;

	if (mode.type == REG)
		return m_r[mode.gen] & size_mask[mode.size];

	unsigned const st = (mode.access == RMW) ? ns32000::ST_RMW : ns32000::ST_ODT;
	u32 const address = (mode.type == TOS) ? SP() : ea(mode);
	u64 data = 0;

	switch (mode.size)
	{
	case SIZE_B: data = mem_read<u8>(st, address); break;
	case SIZE_W: data = mem_read<u16>(st, address); break;
	case SIZE_D: data = mem_read<u32>(st, address); break;
	case SIZE_Q: data = mem_read<u64>(st, address); break;
	}

	m_icount -= top(mode.size, address);

	// post-increment stack pointer
	if (mode.type == TOS && mode.access == READ)
		SP() += mode.size + 1;

	return data;
}

s64 Ns32016::gen_read_sx(addr_mode mode)
{
	u64 data = gen_read(mode);

	switch (mode.size)
	{
	case SIZE_B: data = s8(data); break;
	case SIZE_W: data = s16(data); break;
	case SIZE_D: data = s32(data); break;
	case SIZE_Q: data = s64(data); break;
	}

	return data;
}

void Ns32016::gen_write(addr_mode mode, u64 data)
{
	if (mode.type == REG)
	{
		m_r[mode.gen] = (m_r[mode.gen] & ~size_mask[mode.size]) | (data & size_mask[mode.size]);
		return;
	}

	// pre-decrement stack pointer
	if (mode.type == TOS && mode.access == WRITE)
		SP() -= mode.size + 1;

	u32 const address = (mode.type == TOS) ? SP() : ea(mode);

	switch (mode.size)
	{
	case SIZE_B: mem_write<u8>(ns32000::ST_ODT, address, data); break;
	case SIZE_W: mem_write<u16>(ns32000::ST_ODT, address, data); break;
	case SIZE_D: mem_write<u32>(ns32000::ST_ODT, address, data); break;
	case SIZE_Q: mem_write<u64>(ns32000::ST_ODT, address, data); break;
	}

	m_icount -= top(mode.size, address);
}

bool Ns32016::condition(unsigned const cc)
{
	switch (cc & 15)
	{
	case 0x0: // equal
		return (m_psr & PSR_Z);
	case 0x1: // not equal
		return !(m_psr & PSR_Z);
	case 0x2: // carry set
		return (m_psr & PSR_C);
	case 0x3: // carry clear
		return !(m_psr & PSR_C);
	case 0x4: // higher
		return (m_psr & PSR_L);
	case 0x5: // lower or same
		return !(m_psr & PSR_L);
	case 0x6: // greater than
		return (m_psr & PSR_N);
	case 0x7: // less or equal
		return !(m_psr & PSR_N);
	case 0x8: // flag set
		return (m_psr & PSR_F);
	case 0x9: // flag clear
		return !(m_psr & PSR_F);
	case 0xa: // lower
		return !(m_psr & PSR_L) && !(m_psr & PSR_Z);
	case 0xb: // higher or same
		return (m_psr & PSR_L) || (m_psr & PSR_Z);
	case 0xc: // less than
		return !(m_psr & PSR_N) && !(m_psr & PSR_Z);
	case 0xd: // greater or equal
		return (m_psr & PSR_N) || (m_psr & PSR_Z);
	case 0xe: // unconditionally true
		return true;
	case 0xf: // unconditionally false
		return false;
	}

	// can't happen
	return false;
}

void Ns32016::interrupt(unsigned const trap)
{

	if (trapped && trap > 1) trapped (m_pc, (int) trap);
	unsigned offset = trap * 4;

	switch (trap)
	{
	case NVI:
		// maskable interrupt
		m_sps = m_psr;
		m_psr &= ~(PSR_I | PSR_P | PSR_S | PSR_U | PSR_V | PSR_T);

		if (m_cfg & CFG_I)
		{
			// acknowledge interrupt and read vector
			s8 vector = mem_read<u8>(ns32000::ST_IAM, 0xffff'fe00U & m_address_mask);
			if (vector < 0 && vector >= -16)
			{
				// vectored mode, cascaded
				u32 const cascade = mem_read<u32>(ns32000::ST_ODT, m_intbase + vector * 4);

				vector = mem_read<u8>(ns32000::ST_IAC, cascade);
			}

			offset = vector * 4;
		}
		else
			// acknowledge non-vectored interrupt
			mem_read<u8>(ns32000::ST_IAM, 0xffff'fe00U & m_address_mask);
		break;

	case NMI:
		// non-maskable interrupt
		m_sps = m_psr;
		m_psr &= ~(PSR_I | PSR_P | PSR_S | PSR_U | PSR_V | PSR_T);

		// acknowledge interrupt and discard vector
		mem_read<u8>(ns32000::ST_IAM, 0xffff'ff00U & m_address_mask);
		m_nmi_line = false;
		break;

	case ABT:
	case BER:
		// abort
		SP() = m_ssp;
		m_psr &= ~PSR_P;
		m_sps = m_psr;
		m_psr &= ~(PSR_I | PSR_S | PSR_U | PSR_V | PSR_T);
		break;

	case TRC:
		// trace trap
		m_psr &= ~PSR_P;
		m_sps = m_psr;
		m_psr &= ~(PSR_S | PSR_U | PSR_V | PSR_T);
		break;

	default:
		// traps other than trace
		SP() = m_ssp;
		m_psr = m_sps;
				m_psr &= ~(PSR_P | PSR_S | PSR_U | PSR_V | PSR_T);
		break;
	}

	// push saved program status and mod
	m_sp0 -= 4;
	mem_write<u32>(ns32000::ST_ODT, m_sp0, u32(m_sps) << 16 | m_mod);

	// push return address
	m_sp0 -= 4;
	mem_write<u32>(ns32000::ST_ODT, m_sp0, m_pc);

	if (!(m_cfg & CFG_DE))
	{
		// fetch external procedure descriptor
		u32 const desc = mem_read<u32>(ns32000::ST_ODT, m_intbase + offset);

		// update mod, sb, pc
		m_mod = u16(desc);
		m_sb = mem_read<u32>(ns32000::ST_ODT, m_mod + 0);
		m_pc = mem_read<u32>(ns32000::ST_ODT, m_mod + 8) + (desc >> 16);
	}
	else
		m_pc = mem_read<u32>(ns32000::ST_ODT, m_intbase + offset);

	// TODO: flush queue
	m_sequential = false;

	m_icount -= top(SIZE_W, m_sp0) * 2 + top(SIZE_W, m_intbase + offset) + top(SIZE_D, m_sp0) + top(SIZE_D, m_mod);
}

void Ns32016::lpr(unsigned reg, addr_mode const mode, bool user, unsigned &tex)
{
	switch (reg)
	{
	case 0x0:
		m_psr = ((m_psr & 0xff00) | u8(gen_read(mode))) & PSR_MSK();
		break;
	case 0x8:
		m_fp = gen_read(mode);
		break;
	case 0x9:
		SP() = gen_read(mode);
		break;
	case 0xa:
		m_sb = gen_read(mode);
		break;
	case 0xd:
		if (!user)
		{
			u32 const src = gen_read(mode);

			if (mode.size == SIZE_B)
				m_psr = ((m_psr & 0xff00) | u8(src)) & PSR_MSK();
			else
				m_psr = src & PSR_MSK();
		}
		else
			interrupt(ILL);
		break;
	case 0xe:
		if (!user)
			m_intbase = gen_read(mode);
		else
			interrupt(ILL);
		break;
	case 0xf:
		m_mod = gen_read(mode);
		break;
	default:
		interrupt(UND);
		break;
	}

	// TODO: tcy 19-33
	tex = mode.tea + 19;
}

void Ns32016::spr(unsigned reg, addr_mode const mode, bool user, unsigned &tex)
{
	switch (reg)
	{
	case 0x0:
		gen_write(mode, u8(m_psr));
		break;
	case 0x8:
		gen_write(mode, m_fp);
		break;
	case 0x9:
		gen_write(mode, SP());
		break;
	case 0xa:
		gen_write(mode, m_sb);
		break;
	case 0xd:
		if (!user)
			gen_write(mode, m_psr);
		else
			interrupt(ILL);
		break;
	case 0xe:
		if (!user)
			gen_write(mode, m_intbase);
		else
			interrupt(ILL);
		break;
	case 0xf:
		gen_write(mode, m_mod);
		break;
	default:
		interrupt(UND);
		break;
	}

	// TODO: tcy 21-27
	tex = mode.tea + 21;
}

void Ns32016::execute_run()
{
	while (m_icount > 0)
	{
		if (m_wait)
		{
			
			m_icount = 0;
			continue;
		}

		try
		{
			if (m_nmi_line)
			{

				// service interrupt
				interrupt(NMI);
			}
			else if (m_int_line && (m_psr & PSR_I))
			{

				// service interrupt
				interrupt(NVI);
			}

			// update trace pending
			if (m_psr & PSR_T)
				m_psr |= PSR_P;
			else
				m_psr &= ~PSR_P;

			if (trace) trace (m_pc);

			// save state
			m_ssp = SP();
			m_sps = m_psr;

			unsigned bytes = 0;
			u8 const opbyte = fetch<u8>(bytes);
			unsigned tex = 1;

			if ((opbyte & 15) == 10)
			{
				// format 0: cccc 1010
				// Bcond dst
				//       disp
				s32 const dst = displacement(bytes);

				if (condition(BIT(opbyte, 4, 4)))
				{
					m_pc += dst;
					m_sequential = false;
					tex = 6;
				}
				else
					tex = 7;
			}
			else if ((opbyte & 15) == 2)
			{
				// format 1: oooo 0010
				switch (BIT(opbyte, 4, 4))
				{
				case 0x0:
					// BSR dst
					//     disp
					{
						s32 const dst = displacement(bytes);

						SP() -= 4;
						mem_write<u32>(ns32000::ST_ODT, SP(), m_pc + bytes);

						m_pc += dst;
						m_sequential = false;
						tex = top(SIZE_D, SP()) + 6;
					}
					break;
				case 0x1:
					// RET constant
					//     disp
					{
						s32 const constant = displacement(bytes);

						u32 const addr = mem_read<u32>(ns32000::ST_ODT, SP());
						SP() += 4;

						m_pc = addr;
						m_sequential = false;
						tex = top(SIZE_D, SP()) + 2;
						SP() += constant;
					}
					break;
				case 0x2:
					// CXP index
					//     disp
					{
						s32 const index = displacement(bytes);

						u32 const link_base = mem_read<u32>(ns32000::ST_ODT, m_mod + 4);
						u32 const desc = mem_read<u32>(ns32000::ST_ODT, link_base + index * 4);

						SP() -= 4;
						mem_write<u16>(ns32000::ST_ODT, SP(), m_mod);
						SP() -= 4;
						mem_write<u32>(ns32000::ST_ODT, SP(), m_pc + bytes);

						u16 const mod = u16(desc);
						u32 const sb = mem_read<u32>(ns32000::ST_ODT, mod + 0);
						u32 const pc = mem_read<u32>(ns32000::ST_ODT, mod + 8) + (desc >> 16);

						tex = top(SIZE_D, m_mod + 4) + top(SIZE_W, link_base + index * 4) * 2 + top(SIZE_W, SP()) + top(SIZE_D, SP()) + top(SIZE_D, mod) * 2 + 16;

						m_pc = pc;
						m_mod = mod;
						m_sb = sb;
						m_sequential = false;
					}
					break;
				case 0x3:
					// RXP constant
					//     disp
					{
						s32 const constant = displacement(bytes);

						u32 const pc = mem_read<u32>(ns32000::ST_ODT, SP());
						SP() += 4;
						u16 const mod = mem_read<u16>(ns32000::ST_ODT, SP());
						SP() += 4;
						u32 const sb = mem_read<u32>(ns32000::ST_ODT, mod);

						tex = top(SIZE_D, SP()) + top(SIZE_W, SP()) + top(SIZE_D, mod) + 2;

						m_pc = pc;
						m_mod = mod;
						m_sb = sb;
						SP() += constant;
						m_sequential = false;
					}
					break;
				case 0x4:
					// RETT constant
					//      disp
					if (!(m_psr & PSR_U))
					{
						s32 const constant = displacement(bytes);

						u32 const pc = mem_read<u32>(ns32000::ST_ODT, SP() + 0);
						u16 const psr = mem_read<u16>(ns32000::ST_ODT, SP() + 6) & PSR_MSK();

						if (!(m_cfg & CFG_DE))
						{
							u16 const mod = mem_read<u16>(ns32000::ST_ODT, SP() + 4);
							u32 const sb = mem_read<u32>(ns32000::ST_ODT, mod);

							m_mod = mod;
							m_sb = sb;

							tex = top(SIZE_D, SP()) + top(SIZE_W, SP()) * 2 + top(SIZE_D, mod) + 35;
						}
						else
							tex = top(SIZE_D, SP()) + top(SIZE_W, SP()) + 35;

						SP() += 8;

						m_pc = pc;
						m_psr = psr;
						SP() += constant;

						m_sequential = false;
					}
					else
						interrupt(ILL);
					break;
				case 0x5:
					// RETI
					if (!(m_psr & PSR_U))
					{
						// end of interrupt, master
						s8 vector = mem_read<u8>(ns32000::ST_EIM, 0xffff'fe00U & m_address_mask);

						// check for vectored mode
						if (m_cfg & CFG_I)
						{
							if (vector < 0 && vector >= -16)
							{
								u32 const cascade = mem_read<u32>(ns32000::ST_ODT, m_intbase + vector * 4);

								// end of interrupt, cascaded
								vector = mem_read<u8>(ns32000::ST_EIC, cascade);
							}
						}

						u32 const pc = mem_read<u32>(ns32000::ST_ODT, SP() + 0);
						u16 const psr = mem_read<u16>(ns32000::ST_ODT, SP() + 6) & PSR_MSK();

						if (!(m_cfg & CFG_DE))
						{
							u16 const mod = mem_read<u16>(ns32000::ST_ODT, SP() + 4);
							u32 const sb = mem_read<u32>(ns32000::ST_ODT, mod);

							m_mod = mod;
							m_sb = sb;

							tex = top(SIZE_B) + top(SIZE_W, SP()) * 3 + top(SIZE_D) * 3 + 39;
						}
						else
							tex = top(SIZE_B) + top(SIZE_W, SP()) * 2 + top(SIZE_D) * 2 + 39;

						SP() += 8;

						m_pc = pc;
						m_psr = psr;

						m_sequential = false;
					}
					else
						interrupt(ILL);
					break;
				case 0x6:
					// SAVE reglist
					//      imm
					{
						u8 const reglist = fetch<u8>(bytes);

						tex = 13;
						for (unsigned i = 0; i < 8; i++)
						{
							if (BIT(reglist, i))
							{
								SP() -= 4;
								mem_write<u32>(ns32000::ST_ODT, SP(), m_r[i]);
								tex += top(SIZE_D, SP()) + 4;
							}
						}
					}
					break;
				case 0x7:
					// RESTORE reglist
					//         imm
					{
						u8 const reglist = fetch<u8>(bytes);

						tex = 12;
						for (unsigned i = 0; i < 8; i++)
						{
							if (BIT(reglist, i))
							{
								m_r[7 - i] = mem_read<u32>(ns32000::ST_ODT, SP());
								tex += top(SIZE_D, SP()) + 5;
								SP() += 4;
							}
						}
					}
					break;
				case 0x8:
					// ENTER reglist,constant
					//       imm,disp
					{
						u8 const reglist = fetch<u8>(bytes);
						s32 const constant = displacement(bytes);

						SP() -= 4;
						mem_write<u32>(ns32000::ST_ODT, SP(), m_fp);
						u32 const fp = SP();
						tex = top(SIZE_D, SP()) + 18;
						SP() -= constant;

						for (unsigned i = 0; i < 8; i++)
						{
							if (BIT(reglist, i))
							{
								SP() -= 4;
								mem_write<u32>(ns32000::ST_ODT, SP(), m_r[i]);
								tex += top(SIZE_D, SP()) + 4;
							}
						}

						m_fp = fp;
					}
					break;
				case 0x9:
					// EXIT reglist
					//      imm
					{
						u8 const reglist = fetch<u8>(bytes);

						tex = 17;
						for (unsigned i = 0; i < 8; i++)
						{
							if (BIT(reglist, i))
							{
								m_r[7 - i] = mem_read<u32>(ns32000::ST_ODT, SP());
								tex += top(SIZE_D, SP()) + 5;
								SP() += 4;
							}
						}
						SP() = m_fp;
						m_fp = mem_read<u32>(ns32000::ST_ODT, SP());
						tex += top(SIZE_D, SP());
						SP() += 4;
					}
					break;
				case 0xa:
					// NOP
					tex = 3;
					break;
				case 0xb:
					// WAIT
					m_wait = true;
					tex = 6;
					break;
				case 0xc:
					// DIA
					tex = 3;
					m_sequential = false;
					break;
				case 0xd:
					// FLAG
					if (m_psr & PSR_F)
					{
						interrupt(FLG);
						tex = 44;
					}
					else
						tex = 6;
					break;
				case 0xe:
					// SVC
					interrupt(SVC);
					tex = 40;
					break;
				case 0xf:
					// BPT
					interrupt(BPT);
					tex = 40;
					break;
				}
			}
			else if ((opbyte & 15) == 12 || (opbyte & 15) == 13 || (opbyte & 15) == 15)
			{
				// format 2: gggg gsss sooo 11ii
				u16 const opword = (u16(fetch<u8>(bytes)) << 8) | opbyte;

				// HACK: use reserved mode for second unused type
				addr_mode mode[] = { addr_mode(BIT(opword, 11, 5)), addr_mode(0x13) };

				unsigned const quick = BIT(opword, 7, 4);
				size_code const size = size_code(opbyte & 3);

				switch (BIT(opbyte, 4, 3))
				{
				case 0:
					// ADDQi src,dst
					//       quick,gen
					//             rmw.i
					{
						mode[0].rmw_i(size);
						decode(mode, bytes);

						u32 const src1 = util::sext(quick, 4) & size_mask[size];
						u32 const src2 = gen_read(mode[0]);

						u32 const dst = (src1 + src2) & size_mask[size];

						// carry
						if (dst < src1)
							m_psr |= PSR_C;
						else
							m_psr &= ~PSR_C;

						// overflow
						unsigned const sign_bit = (size + 1) * 8 - 1;
						if (BIT(~(src1 ^ src2) & (src1 ^ dst), sign_bit))
							m_psr |= PSR_F;
						else
							m_psr &= ~PSR_F;

						gen_write(mode[0], dst);

						tex = (mode[0].type == REG) ? 4 : mode[0].tea + 6;
					}
					break;
				case 1:
					// CMPQi src1,src2
					//       quick,gen
					//             read.i
					{
						mode[0].read_i(size);
						decode(mode, bytes);

						u32 const src1 = util::sext(quick, 4) & size_mask[size];
						u32 const src2 = gen_read(mode[0]);

						m_psr &= ~(PSR_N | PSR_Z | PSR_L);

						if ((size == SIZE_D && s32(src1) > s32(src2))
						|| ((size == SIZE_W && s16(src1) > s16(src2))
						|| ((size == SIZE_B && s8(src1) > s8(src2)))))
							m_psr |= PSR_N;

						if (src1 == src2)
							m_psr |= PSR_Z;

						if ((size == SIZE_D && u32(src1) > u32(src2))
						|| ((size == SIZE_W && u16(src1) > u16(src2))
						|| ((size == SIZE_B && u8(src1) > u8(src2)))))
							m_psr |= PSR_L;

						tex = (mode[0].type == REG) ? 3 : mode[0].tea + 3;
					}
					break;
				case 2:
					// SPRi procreg,dst
					//      short,gen
					//            write.i
					mode[0].write_i(size);
					decode(mode, bytes);

					spr(quick, mode[0], m_psr & PSR_U, tex);
					break;
				case 3:
					// Scondi dst
					//        gen
					//        write.i
					{
						mode[0].write_i(size);
						decode(mode, bytes);

						bool const dst = condition(quick);
						gen_write(mode[0], dst);

						tex = mode[0].tea + (dst ? 10 : 9);
					}
					break;
				case 4:
					// ACBi inc,index,dst
					//      quick,gen,disp
					//            rmw.i
					{
						mode[0].rmw_i(size);
						decode(mode, bytes);

						s32 const inc = util::sext(quick, 4);
						u32 index = gen_read(mode[0]);
						s32 const dst = displacement(bytes);

						index += inc;
						gen_write(mode[0], index);

						if (index & size_mask[size])
						{
							m_pc += dst;
							m_sequential = false;

							tex = (mode[0].type == REG) ? 17 : mode[0].tea + 15;
						}
						else
							tex = (mode[0].type == REG) ? 18 : mode[0].tea + 16;
					}
					break;
				case 5:
					// MOVQi src,dst
					//       quick,gen
					//             write.i
					mode[0].write_i(size);
					decode(mode, bytes);

					gen_write(mode[0], util::sext(quick, 4));

					tex = (mode[0].type == REG) ? 3 : mode[0].tea + 2;
					break;
				case 6:
					// LPRi procreg,src
					//      short,gen
					//            read.i
					mode[0].read_i(size);
					decode(mode, bytes);

					lpr(quick, mode[0], m_psr & PSR_U, tex);
					break;
				case 7:
					// format 3: gggg gooo o111 11ii
					switch (BIT(opword, 7, 4))
					{
					case 0x0:
						// CXPD desc
						//      gen
						//      addr
						if (size == SIZE_D)
						{
							mode[0].addr();
							decode(mode, bytes);

							u32 const address = ea(mode[0]);

							SP() -= 4;
							mem_write<u16>(ns32000::ST_ODT, SP(), m_mod);
							SP() -= 4;
							mem_write<u32>(ns32000::ST_ODT, SP(), m_pc + bytes);

							u32 const desc = mem_read<u32>(ns32000::ST_ODT, address);
							u16 const mod = u16(desc);
							u32 const sb = mem_read<u32>(ns32000::ST_ODT, mod + 0);
							u32 const pc = mem_read<u32>(ns32000::ST_ODT, mod + 8) + (desc >> 16);

							tex = mode[0].tea + top(SIZE_W, address) * 3 + top(SIZE_D, mod) * 3 + 13;

							m_pc = pc;
							m_mod = mod;
							m_sb = sb;
							m_sequential = false;
						}
						else
							interrupt(UND);
						break;
					case 0x2:
						// BICPSRi src
						//         gen
						//         read.[BW]
						if (size == SIZE_B || size == SIZE_W)
						{
							mode[0].read_i(size);
							decode(mode, bytes);

							if (size == SIZE_B || !(m_psr & PSR_U))
							{
								u16 const src = gen_read(mode[0]);

								m_psr &= ~src;

								tex = mode[0].tea + ((size == SIZE_B) ? 18 : 30);
							}
							else
								interrupt(ILL);
						}
						else
							interrupt(UND);
						break;
					case 0x4:
						// JUMP dst
						//      gen
						//      addr
						if (size == SIZE_D)
						{
							mode[0].addr();
							decode(mode, bytes);

							m_pc = ea(mode[0]);
							m_sequential = false;

							tex = mode[0].tea + 2;
						}
						else
							interrupt(UND);
						break;
					case 0x6:
						// BISPSRi src
						//         gen
						//         read.[BW]
						if (size == SIZE_B || size == SIZE_W)
						{
							mode[0].read_i(size);
							decode(mode, bytes);

							if (size == SIZE_B || !(m_psr & PSR_U))
							{
								u16 const src = gen_read(mode[0]);

								m_psr |= src & PSR_MSK();

								tex = mode[0].tea + ((size == SIZE_B) ? 18 : 30);
							}
							else
								interrupt(ILL);
						}
						else
							interrupt(UND);
						break;
					case 0xa:
						// ADJSPi src
						//        gen
						//        read.i
						{
							mode[0].read_i(size);
							decode(mode, bytes);

							s32 const src = gen_read_sx(mode[0]);

							SP() -= src;

							tex = mode[0].tea + 6;
						}
						break;
					case 0xc:
						// JSR dst
						//     gen
						//     addr
						if (size == SIZE_D)
						{
							mode[0].addr();
							decode(mode, bytes);

							SP() -= 4;
							mem_write<u32>(ns32000::ST_ODT, SP(), m_pc + bytes);

							m_pc = ea(mode[0]);
							m_sequential = false;

							// TODO: where does the TOPi come from?
							tex = mode[0].tea + top(SIZE_D, SP()) + top(size) + 5;
						}
						else
							interrupt(UND);
						break;
					case 0xe:
						// CASEi src
						//       gen
						//       read.i
						{
							mode[0].read_i(size);
							decode(mode, bytes);

							s32 const src = gen_read_sx(mode[0]);

							m_pc += src;
							m_sequential = false;

							tex = mode[0].tea + 4;
						}
						break;
					default:
						interrupt(UND);
						break;
					}
					break;
				}
			}
			else if ((opbyte & 3) != 2)
			{
				// format 4: xxxx xyyy yyoo ooii
				u16 const opword = (u16(fetch<u8>(bytes)) << 8) | opbyte;

				addr_mode mode[] = { addr_mode(BIT(opword, 11, 5)), addr_mode(BIT(opword, 6, 5)) };
				size_code const size = size_code(opbyte & 3);

				switch (BIT(opbyte, 2, 4))
				{
				case 0x0:
					// ADDi src,dst
					//      gen,gen
					//      read.i,rmw.i
					{
						mode[0].read_i(size);
						mode[1].rmw_i(size);
						decode(mode, bytes);

						u32 const src1 = gen_read(mode[0]);
						u32 const src2 = gen_read(mode[1]);

						u32 const dst = (src1 + src2) & size_mask[size];

						// carry
						if (dst < src1)
							m_psr |= PSR_C;
						else
							m_psr &= ~PSR_C;

						// overflow
						unsigned const sign_bit = (size + 1) * 8 - 1;
						if (BIT(~(src1 ^ src2) & (src1 ^ dst), sign_bit))
							m_psr |= PSR_F;
						else
							m_psr &= ~PSR_F;

						gen_write(mode[1], dst);

						if (mode[1].type != REG)
							tex = mode[0].tea + mode[1].tea + 3;
						else if (mode[0].type != REG)
							tex = mode[0].tea + 4;
						else
							tex = 4;
					}
					break;
				case 0x1:
					// CMPi src1,src2
					//      gen,gen
					//      read.i,read.i
					{
						mode[0].read_i(size);
						mode[1].read_i(size);
						decode(mode, bytes);

						u32 const src1 = gen_read(mode[0]);
						u32 const src2 = gen_read(mode[1]);

						m_psr &= ~(PSR_N | PSR_Z | PSR_L);

						if ((size == SIZE_D && s32(src1) > s32(src2))
						|| ((size == SIZE_W && s16(src1) > s16(src2))
						|| ((size == SIZE_B && s8(src1) > s8(src2)))))
							m_psr |= PSR_N;

						if (src1 == src2)
							m_psr |= PSR_Z;

						if ((size == SIZE_D && u32(src1) > u32(src2))
						|| ((size == SIZE_W && u16(src1) > u16(src2))
						|| ((size == SIZE_B && u8(src1) > u8(src2)))))
							m_psr |= PSR_L;

						if (mode[1].type != REG)
							tex = mode[0].tea + mode[1].tea + 3;
						else if (mode[0].type != REG)
							tex = mode[0].tea + 3;
						else
							tex = 3;
					}
					break;
				case 0x2:
					// BICi src,dst
					//      gen,gen
					//      read.i,rmw.i
					{
						mode[0].read_i(size);
						mode[1].rmw_i(size);
						decode(mode, bytes);

						u32 const src = gen_read(mode[0]);
						u32 const dst = gen_read(mode[1]);

						gen_write(mode[1], dst & ~src);

						if (mode[1].type != REG)
							tex = mode[0].tea + mode[1].tea + 3;
						else if (mode[0].type != REG)
							tex = mode[0].tea + 4;
						else
							tex = 4;
					}
					break;
				case 0x4:
					// ADDCi src,dst
					//      gen,gen
					//      read.i,rmw.i
					{
						mode[0].read_i(size);
						mode[1].rmw_i(size);
						decode(mode, bytes);

						u32 const src1 = gen_read(mode[0]);
						u32 const src2 = gen_read(mode[1]);

						u32 const sum1 = (src1 + src2) & size_mask[size];
						u32 const dst = (sum1 + (m_psr & PSR_C)) & size_mask[size];

						// carry
						if (sum1 < src1 || dst < sum1)
							m_psr |= PSR_C;
						else
							m_psr &= ~PSR_C;

						// overflow
						unsigned const sign_bit = (size + 1) * 8 - 1;
						if (BIT(~(src1 ^ src2) & (src1 ^ dst), sign_bit))
							m_psr |= PSR_F;
						else
							m_psr &= ~PSR_F;

						gen_write(mode[1], dst);

						if (mode[1].type != REG)
							tex = mode[0].tea + mode[1].tea + 3;
						else if (mode[0].type != REG)
							tex = mode[0].tea + 4;
						else
							tex = 4;
					}
					break;
				case 0x5:
					// MOVi src,dst
					//      gen,gen
					//      read.i,write.i
					{
						mode[0].read_i(size);
						mode[1].write_i(size);
						decode(mode, bytes);

						// special-case non-masked source data when moving from
						// register to memory; see comments in mem_write()
						u32 const src = (mode[0].type == REG) ? m_r[mode[0].gen] : gen_read(mode[0]);

						gen_write(mode[1], src);

						if (mode[1].type != REG)
							tex = mode[0].tea + mode[1].tea + 1;
						else if (mode[0].type != REG)
							tex = mode[0].tea + 3;
						else
							tex = 3;
					}
					break;
				case 0x6:
					// ORi src,dst
					//      gen,gen
					//      read.i,rmw.i
					{
						mode[0].read_i(size);
						mode[1].rmw_i(size);
						decode(mode, bytes);

						u32 const src = gen_read(mode[0]);
						u32 const dst = gen_read(mode[1]);

						gen_write(mode[1], src | dst);

						if (mode[1].type != REG)
							tex = mode[0].tea + mode[1].tea + 3;
						else if (mode[0].type != REG)
							tex = mode[0].tea + 4;
						else
							tex = 4;
					}
					break;
				case 0x8:
					// SUBi src,dst
					//      gen,gen
					//      read.i,rmw.i
					{
						mode[0].read_i(size);
						mode[1].rmw_i(size);
						decode(mode, bytes);

						u32 const src1 = gen_read(mode[0]);
						u32 const src2 = gen_read(mode[1]);

						u32 const dst = src2 - src1;

						// borrow
						if (src2 < src1)
							m_psr |= PSR_C;
						else
							m_psr &= ~PSR_C;

						// overflow
						unsigned const sign_bit = (size + 1) * 8 - 1;
						if (BIT((src1 ^ src2) & (src2 ^ dst), sign_bit))
							m_psr |= PSR_F;
						else
							m_psr &= ~PSR_F;

						gen_write(mode[1], dst);

						if (mode[1].type != REG)
							tex = mode[0].tea + mode[1].tea + 3;
						else if (mode[0].type != REG)
							tex = mode[0].tea + 4;
						else
							tex = 4;
					}
					break;
				case 0x9:
					// ADDR src,dst
					//      gen,gen
					//      addr,write.D
					if (size == SIZE_D)
					{
						mode[0].addr();
						mode[1].write_i(size);
						decode(mode, bytes);

						gen_write(mode[1], ea(mode[0]));

						tex = (mode[1].type == REG) ? mode[0].tea + 3 : mode[0].tea + mode[1].tea + 2;
					}
					else
						interrupt(UND);
					break;
				case 0xa:
					// ANDi src,dst
					//      gen,gen
					//      read.i,rmw.i
					{
						mode[0].read_i(size);
						mode[1].rmw_i(size);
						decode(mode, bytes);

						u32 const src = gen_read(mode[0]);
						u32 const dst = gen_read(mode[1]);

						gen_write(mode[1], src & dst);

						if (mode[1].type != REG)
							tex = mode[0].tea + mode[1].tea + 3;
						else if (mode[0].type != REG)
							tex = mode[0].tea + 4;
						else
							tex = 4;
					}
					break;
				case 0xc:
					// SUBCi src,dst
					//      gen,gen
					//      read.i,rmw.i
					{
						mode[0].read_i(size);
						mode[1].rmw_i(size);
						decode(mode, bytes);

						u32 const src1 = gen_read(mode[0]);
						u32 const src2 = gen_read(mode[1]);

						u32 const dst = src2 - src1 - (m_psr & PSR_C);

						// borrow
						if (src2 < src1 || (src2 == src1 && (m_psr & PSR_C)))
							m_psr |= PSR_C;
						else
							m_psr &= ~PSR_C;

						// overflow
						unsigned const sign_bit = (size + 1) * 8 - 1;
						if (BIT((src1 ^ src2) & (src2 ^ dst), sign_bit))
							m_psr |= PSR_F;
						else
							m_psr &= ~PSR_F;

						gen_write(mode[1], dst);

						if (mode[1].type != REG)
							tex = mode[0].tea + mode[1].tea + 3;
						else if (mode[0].type != REG)
							tex = mode[0].tea + 4;
						else
							tex = 4;
					}
					break;
				case 0xd:
					// TBITi offset,base
					//       gen,gen
					//       read.i,regaddr
					{
						mode[0].read_i(size);
						mode[1].regaddr();
						decode(mode, bytes);

						s32 const offset = gen_read_sx(mode[0]);

						if (mode[1].type == REG)
						{
							if (BIT(m_r[mode[1].gen], offset & 31))
								m_psr |= PSR_F;
							else
								m_psr &= ~PSR_F;

							tex = mode[0].tea + 4;
						}
						else
						{
							u8 const byte = mem_read<u8>(ns32000::ST_ODT, ea(mode[1]) + (offset >> 3));

							if (BIT(byte, offset & 7))
								m_psr |= PSR_F;
							else
								m_psr &= ~PSR_F;

							tex = mode[0].tea + mode[1].tea + top(SIZE_B) + 14;
						}
					}
					break;
				case 0xe:
					// XORi src,dst
					//      gen,gen
					//      read.i,rmw.i
					{
						mode[0].read_i(size);
						mode[1].rmw_i(size);
						decode(mode, bytes);

						u32 const src = gen_read(mode[0]);
						u32 const dst = gen_read(mode[1]);

						gen_write(mode[1], src ^ dst);

						if (mode[1].type != REG)
							tex = mode[0].tea + mode[1].tea + 3;
						else if (mode[0].type != REG)
							tex = mode[0].tea + 4;
						else
							tex = 4;
					}
					break;
				}
			}
			else switch (opbyte)
			{
			case 0x0e:
				// format 5: 0000 0sss s0oo ooii 0000 1110
				{
					u16 const opword = fetch<u16>(bytes);

					size_code const size = size_code(opword & 3);

					// string instruction options
					bool const translate = BIT(opword, 7);
					bool const backward = BIT(opword, 8);
					unsigned const uw = BIT(opword, 9, 2);

					switch (BIT(opword, 2, 4))
					{
					case 0:
						// MOVSi options
						tex = (translate || backward || uw) ? 54 : 18;

						m_psr &= ~PSR_F;
						while (m_r[0])
						{
							u32 data =
								(size == SIZE_D) ? mem_read<u32>(ns32000::ST_ODT, m_r[1]) :
								(size == SIZE_W) ? mem_read<u16>(ns32000::ST_ODT, m_r[1]) :
								mem_read<u8>(ns32000::ST_ODT, m_r[1]);

							if (translate)
								data = mem_read<u8>(ns32000::ST_ODT, m_r[3] + u8(data));

							tex += top(size, m_r[1]) + (translate ? top(SIZE_B) + 27 : (backward || uw) ? 24 : 13);

							bool const match = !((m_r[4] ^ data) & size_mask[size]);
							if ((uw == 1 && !match) || (uw == 3 && match))
							{
								m_psr |= PSR_F;
								break;
							}

							if (size == SIZE_D)
								mem_write<u32>(ns32000::ST_ODT, m_r[2], data);
							else if (size == SIZE_W)
								mem_write<u16>(ns32000::ST_ODT, m_r[2], data);
							else
								mem_write<u8>(ns32000::ST_ODT, m_r[2], data);

							tex += top(size, m_r[2]);

							if (backward)
							{
								m_r[1] -= size + 1;
								m_r[2] -= size + 1;
							}
							else
							{
								m_r[1] += size + 1;
								m_r[2] += size + 1;
							}

							m_r[0]--;
						}
						break;
					case 1:
						// CMPSi options
						tex = 53;

						m_psr |= PSR_Z;
						m_psr &= ~(PSR_N | PSR_F | PSR_L);
						while (m_r[0])
						{
							u32 src1 =
								(size == SIZE_D) ? mem_read<u32>(ns32000::ST_ODT, m_r[1]) :
								(size == SIZE_W) ? mem_read<u16>(ns32000::ST_ODT, m_r[1]) :
								mem_read<u8>(ns32000::ST_ODT, m_r[1]);
							u32 src2 =
								(size == SIZE_D) ? mem_read<u32>(ns32000::ST_ODT, m_r[2]) :
								(size == SIZE_W) ? mem_read<u16>(ns32000::ST_ODT, m_r[2]) :
								mem_read<u8>(ns32000::ST_ODT, m_r[2]);

							if (translate)
								src1 = mem_read<u8>(ns32000::ST_ODT, m_r[3] + u8(src1));

							tex += top(size, m_r[1]) + top(size, m_r[2]) + (translate ? top(SIZE_B) + 38 : 35);

							bool const match = !((m_r[4] ^ src1) & size_mask[size]);
							if ((uw == 1 && !match) || (uw == 3 && match))
							{
								m_psr |= PSR_F;
								break;
							}

							if (src1 != src2)
							{
								m_psr &= ~PSR_Z;

								if ((size == SIZE_D && s32(src1) > s32(src2))
								|| ((size == SIZE_W && s16(src1) > s16(src2))
								|| ((size == SIZE_B && s8(src1) > s8(src2)))))
									m_psr |= PSR_N;

								if ((size == SIZE_D && u32(src1) > u32(src2))
								|| ((size == SIZE_W && u16(src1) > u16(src2))
								|| ((size == SIZE_B && u8(src1) > u8(src2)))))
									m_psr |= PSR_L;

								break;
							}

							if (backward)
							{
								m_r[1] -= size + 1;
								m_r[2] -= size + 1;
							}
							else
							{
								m_r[1] += size + 1;
								m_r[2] += size + 1;
							}

							m_r[0]--;
						}
						break;
					case 2:
						// SETCFG cfglist
						//        short
						if (!(m_psr & PSR_U))
						{
							if (type() == NS32532)
								m_cfg = BIT(opword, 7, 4) | (CFG_P | CFG_FC | CFG_FM | CFG_FF);
							else if (type() == NS32332)
								m_cfg = BIT(opword, 7, 8);
							else
								m_cfg = BIT(opword, 7, 4);

							tex = 15;
						}
						else
							interrupt(ILL);
						break;
					case 3:
						// SKPSi options
						tex = 51;

						m_psr &= ~PSR_F;
						while (m_r[0])
						{
							u32 data =
								(size == SIZE_D) ? mem_read<u32>(ns32000::ST_ODT, m_r[1]) :
								(size == SIZE_W) ? mem_read<u16>(ns32000::ST_ODT, m_r[1]) :
								mem_read<u8>(ns32000::ST_ODT, m_r[1]);

							if (translate)
								data = mem_read<u8>(ns32000::ST_ODT, m_r[3] + u8(data));

							tex += top(size, m_r[1]) + (translate ? top(SIZE_B) + 30 : 27);

							bool const match = !((m_r[4] ^ data) & size_mask[size]);
							if ((uw == 1 && !match) || (uw == 3 && match))
							{
								m_psr |= PSR_F;
								break;
							}

							if (backward)
								m_r[1] -= size + 1;
							else
								m_r[1] += size + 1;

							m_r[0]--;
						}
						break;
					default:
						// NS32CG16 graphics instructions occupy Format-5 opcodes
						// 4-14 (encoding: nat/DOCS/APPS/INSREVB); on a non-CG16
						// part these are undefined.
						if (m_cg16)
						{
							switch (BIT(opword, 2, 4))
							{
							case 0x7:
								// MOVMPi - move multiple pattern
								//   R0 destination, R1 signed pointer increment (bytes),
								//   R2 unsigned count, R3 source pattern (size i).
								// Writes the pattern R2 times, advancing the destination
								// by R1 after each write; R2 is left zero.
								// timing (Version B, no wait states): 16 + 7*R2 for
								// byte/word, 16 + 8*R2 for doubleword
								tex = 16 + (size == SIZE_D ? 8 : 7) * m_r[2];
								while (m_r[2])
								{
									if (size == SIZE_D)
										mem_write<u32>(ns32000::ST_ODT, m_r[0], m_r[3]);
									else if (size == SIZE_W)
										mem_write<u16>(ns32000::ST_ODT, m_r[0], m_r[3]);
									else
										mem_write<u8>(ns32000::ST_ODT, m_r[0], m_r[3]);

									m_r[0] += m_r[1];
									m_r[2]--;
								}
								break;
							case 0x8:
								// BITWT - bit-aligned word transfer
								//   R0 source, R1 destination, R2 shift (0-15).
								// Reads the source word, zero-extends and shifts it left
								// by R2, ORs it into the destination and writes back, then
								// advances both pointers by two.  The mandatory preceding
								// CMPB R2,0 leaves PSR L clear for a zero shift, which
								// selects a word- rather than doubleword-sized destination
								// read-modify-write (avoiding a touch of the next word).
								{
									unsigned const shift = u8(m_r[2]);
									u32 const src = mem_read<u16>(ns32000::ST_ODT, m_r[0]);

									if (m_psr & PSR_L)
									{
										u32 const dst = mem_read<u32>(ns32000::ST_ODT, m_r[1]);
										mem_write<u32>(ns32000::ST_ODT, m_r[1], dst | (src << shift));

										// timing (Version B): 28 for shift 1-8, +1 per
										// bit beyond 8
										tex = (shift <= 8) ? 28 : 28 + (shift - 8);
									}
									else
									{
										u32 const dst = mem_read<u16>(ns32000::ST_ODT, m_r[1]);
										mem_write<u16>(ns32000::ST_ODT, m_r[1], u16(dst | src));

										// timing (Version B): 16 for a zero shift
										tex = 16;
									}

									m_r[0] += 2;
									m_r[1] += 2;
								}
								break;
							case 0x9:
								// TBITS - test bit string
								//   R0 base, R1 signed bit offset, R2 run length,
								//   R3 maximum run length, R4 maximum bit offset.
								// Counts a run of bits equal to the option S starting at
								// bit R1; terminates on the first opposite bit, on R2
								// reaching R3, or on R1 reaching R4.  L distinguishes a
								// run-length stop (1) from a max-offset stop (0); F holds
								// the value of the last bit tested.
								{
									bool const s = BIT(opword, 7);
									// timing (Version B, no wait states): 27 per bit tested
									tex = 7;

									if (s32(m_r[1]) >= s32(m_r[4]))
									{
										// max offset reached on entry: F = option, L clear
										m_psr &= ~PSR_L;
										if (s)
											m_psr |= PSR_F;
										else
											m_psr &= ~PSR_F;
									}
									else for (;;)
									{
										u32 const byte = mem_read<u8>(ns32000::ST_ODT, m_r[0] + (s32(m_r[1]) >> 3));
										bool const bit = BIT(byte, m_r[1] & 7);
										tex += 27;

										if (bit != s)
										{
											// opposite bit found; R1 left pointing at it
											m_psr |= PSR_L;
											if (bit)
												m_psr |= PSR_F;
											else
												m_psr &= ~PSR_F;
											break;
										}

										m_r[1]++;
										m_r[2]++;

										if (m_r[2] >= m_r[3])
										{
											// maximum run length reached
											m_psr |= PSR_L;
											if (bit)
												m_psr |= PSR_F;
											else
												m_psr &= ~PSR_F;
											break;
										}
										if (s32(m_r[1]) >= s32(m_r[4]))
										{
											// maximum bit offset reached
											m_psr &= ~PSR_L;
											if (bit)
												m_psr |= PSR_F;
											else
												m_psr &= ~PSR_F;
											break;
										}
									}
								}
								break;
							case 0xb:
								// SBITPS - set bit perpendicular string
								//   R0 base, R1 signed bit offset, R2 run length,
								//   R3 signed destination warp.
								// Sets R2 bits, stepping the bit offset by the warp after
								// each so that horizontal, vertical and 45-degree lines can
								// be drawn.
								// timing (Version B, no wait states): 8 + 34*R2
								tex = 8 + 34 * m_r[2];
								while (m_r[2])
								{
									u32 const addr = m_r[0] + (s32(m_r[1]) >> 3);
									u8 const byte = mem_read<u8>(ns32000::ST_ODT, addr);
									mem_write<u8>(ns32000::ST_ODT, addr, byte | (1U << (m_r[1] & 7)));

									m_r[1] += m_r[3];
									m_r[2]--;
								}
								break;
							case 0xd:
								// SBITS - set bit string
								//   R0 base, R1 signed bit offset, R2 run length,
								//   R3 address of the mask look-up table (Figure 1: eight
								//   bit-offset groups of 32 doublewords, entry =
								//   ((2^runlen - 1) << bitoffset)).
								// Sets R2 contiguous bits.  A run longer than 25 bits is
								// not set in hardware: the destination doubleword is read,
								// PSR F is set, and software is expected to take over.
								{
									u32 const addr = m_r[0] + (s32(m_r[1]) >> 3);
									unsigned const bitoff = m_r[1] & 7;

									if (m_r[2] > 25)
									{
										(void)mem_read<u32>(ns32000::ST_ODT, addr);
										m_psr |= PSR_F;

										// timing (Version B, no wait states): 42 when R2 > 25
										tex = 42;
									}
									else
									{
										u32 const mask = mem_read<u32>(ns32000::ST_ODT, m_r[3] + (bitoff * 32 + m_r[2]) * 4);
										u32 const dst = mem_read<u32>(ns32000::ST_ODT, addr);
										mem_write<u32>(ns32000::ST_ODT, addr, dst | mask);
										m_psr &= ~PSR_F;

										// timing (Version B, no wait states): 39 when R2 <= 25
										tex = 39;
									}
								}
								break;
							case 0x4: // BBSTOD - bit-block source -> destination
							case 0x6: // BBOR   - bit-block OR
							case 0xa: // BBAND  - bit-block AND
							case 0xc: // BBFOR  - bit-block fast OR
							case 0xe: // BBXOR  - bit-block XOR
								// BITBLT series - bit-aligned block transfer.  Operands:
								//   R0 source base, R1 destination base, R2 shift (0-15),
								//   R3 height in lines, R4 first mask, R5 second mask,
								//   R6 adjusted source warp, R7 adjusted destination warp,
								//   0(sp) width in words.
								// Each line transfers `width` words: the first word uses
								// the first mask, the last word the second mask, the inner
								// words an all-ones (OR-style) or all-zeros (AND-style)
								// default.  For OR/XOR/FOR the masked source is shifted and
								// OR/XOR-combined into the destination doubleword; for AND
								// the source is combined with a high-order word of ones, the
								// mask is ORed in, the result rotated and ANDed into the
								// destination; for STOD the destination is cleared under the
								// rotated mask before the shifted source is stored.  The -S
								// option complements the source, DA reverses direction; BBFOR
								// has neither.  (The shift-of-zero word-vs-doubleword
								// optimisation gated by the L bit of the mandatory preceding
								// CMPB R2,0 is result-identical here and not modelled.)
								{
									unsigned const op = BIT(opword, 2, 4);
									bool const fast = (op == 0xc);
									bool const invert = !fast && BIT(opword, 7);
									bool const decr = !fast && BIT(opword, 9);
									unsigned const shift = u8(m_r[2]) & 31;
									s32 const step = decr ? -2 : 2;
									u16 const inner = (op == 0xa) ? 0x0000 : 0xffff;
									u32 const width0 = mem_read<u16>(ns32000::ST_ODT, SP());

									// timing (Version B, no wait states): per-op base +
									// (per + inc*(width-2))*height, plus (shift-8)*width*height
									// for shifts greater than eight
									unsigned bbbase, bbper, bbinc;
									switch (op)
									{
									case 0x6: bbbase = 42; bbper = 107; bbinc = 44; break; // BBOR
									case 0xe: bbbase = 44; bbper = 107; bbinc = 44; break; // BBXOR
									case 0xa: bbbase = 45; bbper = 111; bbinc = 44; break; // BBAND
									case 0x4: bbbase = 66; bbper = 170; bbinc = 60; break; // BBSTOD
									default:  // BBFOR
										bbbase = 48;
										if (shift) { bbper = 74; bbinc = 32; } else { bbper = 61; bbinc = 25; }
										break;
									}
									tex = bbbase + u32(s32(bbper) + s32(bbinc) * (s32(width0) - 2)) * m_r[3];
									if (shift > 8)
										tex += (shift - 8) * width0 * m_r[3];
									while (m_r[3])
									{
										u32 width = width0;
										u16 mask = u16(m_r[4]);

										while (width)
										{
											u16 src = mem_read<u16>(ns32000::ST_ODT, m_r[0]);
											if (invert)
												src = u16(~src);
											u32 const dst = mem_read<u32>(ns32000::ST_ODT, m_r[1]);

											u32 result;
											if (op == 0xa)
											{
												// BBAND
												u32 const t = (0xffff'0000U | src) | mask;
												u32 const ss = shift ? ((t << shift) | (t >> (32 - shift))) : t;
												result = dst & ss;
											}
											else
											{
												u32 const ss = (u32(src) & mask) << shift;
												if (op == 0x4)
												{
													// BBSTOD
													u32 const m = mask;
													u32 const rot = shift ? ((m << shift) | (m >> (32 - shift))) : m;
													result = (dst & ~rot) | ss;
												}
												else if (op == 0xe)
													result = dst ^ ss; // BBXOR
												else
													result = dst | ss; // BBOR / BBFOR
											}
											mem_write<u32>(ns32000::ST_ODT, m_r[1], result);

											// every word but the last of the line advances the
											// pointers by two (the warp is applied afterwards)
											if (--width)
											{
												m_r[0] += step;
												m_r[1] += step;
												mask = (width == 1) ? u16(m_r[5]) : inner;
											}
										}

										m_r[0] += m_r[6];
										m_r[1] += m_r[7];
										m_r[3]--;
									}
								}
								break;
							case 0x5:
								// EXTBLT - external bit-aligned block transfer.  Operands:
								//   R0 source base, R1 destination base, R2 width in bytes,
								//   R3 height in lines, R4 horizontal increment in bytes,
								//   R5 current width (working), R6 source warp, R7 dest warp.
								// The shift/mask/logic combine is performed by an external
								// DP8510/DP8511 BITBLT processing unit (BPU).  The instruction
								// itself only runs the bus cycles - read source, read
								// destination, write - and asserts out_bpu() for the duration;
								// a BPU wired up in the driver snoops those cycles via memory
								// taps, latching the source/destination words and substituting
								// its processed output on the write.  With no BPU connected the
								// cycles run as a plain source-to-destination copy.  A cleared
								// PSR L (from a preceding CMPQB 1,2) requests preloading, which
								// primes the BPU pipeline with an extra source word per line.
								// (On the real part that copy only latched with more than one
								// wait state - the bus-cycle timing took priority over the
								// late-arriving data; the supported >1-wait-state case is
								// modelled here.)
								{
									bool const preload = !(m_psr & PSR_L);
									s32 const incr = s32(m_r[4]);

									// timing (Version B, no wait states): 35 + (k + 13*width)*
									// height, k = 17 pre-read (cleared L) else 11; width in
									// words = R2 / horizontal increment
									u32 const ewidth = incr ? u32(s32(m_r[2]) / incr) : 0;
									tex = 35 + ((preload ? 17 : 11) + 13 * ewidth) * m_r[3];

									bpu_window(true);
									while (m_r[3])
									{
										m_r[5] = m_r[2];

										if (preload)
										{
											// preload source word (latched by the BPU tap)
											mem_read<u16>(ns32000::ST_ODT, m_r[0]);
											m_r[0] += incr;
										}

										while (m_r[5])
										{
											u16 const src = mem_read<u16>(ns32000::ST_ODT, m_r[0]);
											// destination read - value discarded here, but the
											// bus cycle is what the BPU's tap latches
											mem_read<u16>(ns32000::ST_ODT, m_r[1]);

											// default behaviour is a plain copy; a BPU tap
											// replaces the written value with output_r()
											mem_write<u16>(ns32000::ST_ODT, m_r[1], src);

											m_r[0] += incr;
											m_r[1] += incr;
											m_r[5] -= incr;
										}

										m_r[0] += m_r[6];
										m_r[1] += m_r[7];
										m_r[3]--;
									}
									bpu_window(false);
								}
								break;
							default: // 0xf reserved
								interrupt(UND);
								break;
							}
						}
						else
							interrupt(UND);
						break;
					}
				}
				break;
			case 0x4e:
				// format 6: xxxx xyyy yyoo ooii 0100 1110
				{
					u16 const opword = fetch<u16>(bytes);

					addr_mode mode[] = { addr_mode(BIT(opword, 11, 5)), addr_mode(BIT(opword, 6, 5)) };
					size_code const size = size_code(opword & 3);

					switch (BIT(opword, 2, 4))
					{
					case 0x0:
						// ROTi count,dst
						//      gen,gen
						//      read.B,rmw.i
						{
							mode[0].read_i(SIZE_B);
							mode[1].rmw_i(size);
							decode(mode, bytes);

							s32 const count = gen_read_sx(mode[0]);
							u32 const src = gen_read(mode[1]);

							unsigned const limit = (size + 1) * 8 - 1;
							u32 const dst = ((src << (count & limit)) & size_mask[size]) | ((src & size_mask[size]) >> (limit - (count & limit) + 1));

							gen_write(mode[1], dst);

							tex = mode[0].tea + mode[1].tea + 14 + (count & limit);
						}
						break;
					case 0x1:
						// ASHi count,dst
						//      gen,gen
						//      read.B,rmw.i
						{
							mode[0].read_i(SIZE_B);
							mode[1].rmw_i(size);
							decode(mode, bytes);

							s32 const count = gen_read_sx(mode[0]);
							s32 const src = gen_read_sx(mode[1]);

							u32 const dst = (count < 0) ? (src >> -count) : (src << count);

							gen_write(mode[1], dst);

							tex = mode[0].tea + mode[1].tea + 14 + std::abs(count);
						}
						break;
					case 0x2:
						// CBITi offset,base
						//       gen,gen
						//       read.i,regaddr
					case 0x3:
						// CBITIi offset,base
						//        gen,gen
						//       read.i,regaddr
						{
							mode[0].read_i(size);
							mode[1].regaddr();
							decode(mode, bytes);

							s32 const offset = gen_read_sx(mode[0]);

							if (mode[1].type == REG)
							{
								if (BIT(m_r[mode[1].gen], offset & 31))
									m_psr |= PSR_F;
								else
									m_psr &= ~PSR_F;

								m_r[mode[1].gen] &= ~(1U << (offset & 31));

								tex = mode[0].tea + 7;
							}
							else
							{
								u32 const byte_ea = ea(mode[1]) + (offset >> 3);
								u8 const byte = mem_read<u8>(ns32000::ST_ODT, byte_ea);

								if (BIT(byte, offset & 7))
									m_psr |= PSR_F;
								else
									m_psr &= ~PSR_F;

								mem_write<u8>(ns32000::ST_ODT, byte_ea, byte & ~(1U << (offset & 7)));

								tex = mode[0].tea + mode[1].tea + top(SIZE_B) * 2 + 15;
							}
						}
						break;
					case 0x4:
						interrupt(UND);
						break;
					case 0x5:
						// LSHi count,dst
						//      gen,gen
						//      read.B,rmw.i
						{
							mode[0].read_i(SIZE_B);
							mode[1].rmw_i(size);
							decode(mode, bytes);

							s32 const count = gen_read_sx(mode[0]);
							u32 const src = gen_read(mode[1]);

							u32 const dst = (count < 0) ? (src >> -count) : (src << count);

							gen_write(mode[1], dst);

							tex = mode[0].tea + mode[1].tea + 14 + std::abs(count);
						}
						break;
					case 0x6:
						// SBITi offset,base
						//       gen,gen
						//       read.i,regaddr
					case 0x7:
						// SBITIi offset,base
						//       gen,gen
						//       read.i,regaddr
						{
							mode[0].read_i(size);
							mode[1].regaddr();
							decode(mode, bytes);

							s32 const offset = gen_read_sx(mode[0]);

							if (mode[1].type == REG)
							{
								if (BIT(m_r[mode[1].gen], offset & 31))
									m_psr |= PSR_F;
								else
									m_psr &= ~PSR_F;

								m_r[mode[1].gen] |= (1U << (offset & 31));

								tex = mode[0].tea + 7;
							}
							else
							{
								u32 const byte_ea = ea(mode[1]) + (offset >> 3);
								u8 const byte = mem_read<u8>(ns32000::ST_ODT, byte_ea);

								if (BIT(byte, offset & 7))
									m_psr |= PSR_F;
								else
									m_psr &= ~PSR_F;

								mem_write<u8>(ns32000::ST_ODT, byte_ea, byte | (1U << (offset & 7)));

								tex = mode[0].tea + mode[1].tea + top(SIZE_B) * 2 + 15;
							}
						}
						break;
					case 0x8:
						// NEGi src,dst
						//      gen,gen
						//      read.i,write.i
						{
							mode[0].read_i(size);
							mode[1].write_i(size);
							decode(mode, bytes);

							u32 const src = gen_read(mode[0]);

							if (src)
								m_psr |= PSR_C;
							else
								m_psr &= ~PSR_C;

							if ((src ^ ~(size_mask[size] >> 1)) & size_mask[size])
							{
								m_psr &= ~PSR_F;
								gen_write(mode[1], -src);
							}
							else
							{
								m_psr |= PSR_F;
								gen_write(mode[1], src);
							}

							tex = mode[0].tea + mode[1].tea + 5;
						}
						break;
					case 0x9:
						// NOTi src,dst
						//      gen,gen
						//      read.i,write.i
						{
							mode[0].read_i(size);
							mode[1].write_i(size);
							decode(mode, bytes);

							u32 const src = gen_read(mode[0]);

							gen_write(mode[1], src ^ 1U);

							tex = mode[0].tea + mode[1].tea + 5;
						}
						break;
					case 0xa:
						interrupt(UND);
						break;
					case 0xb:
						// SUBPi src,dst
						//      gen,gen
						//      read.i,rmw.i
						{
							mode[0].read_i(size);
							mode[1].rmw_i(size);
							decode(mode, bytes);

							u32 const src1 = gen_read(mode[0]);
							u32 const src2 = gen_read(mode[1]);

							// binary coded decimal subtraction with carry
							// TODO: CHECK
							u32 dst = 0;
							bool carry = m_psr & PSR_C;
							unsigned const tcy = carry ? 18 : 16;
							for (unsigned digit = 0; digit < (size + 1) * 2; digit++)
							{
								signed sum = BIT(src2, digit * 4, 4) - BIT(src1, digit * 4, 4) - carry;

								if (sum < 0)
								{
									sum = sum + 10;
									carry = true;
								}
								else
									carry = false;

								dst |= sum << digit * 4;
							}

							if (carry)
								m_psr |= PSR_C;
							else
								m_psr &= ~PSR_C;

							gen_write(mode[1], dst);

							tex = mode[0].tea + mode[1].tea + tcy;
						}
						break;
					case 0xc:
						// ABSi src,dst
						//      gen,gen
						//      read.i,write.i
						{
							mode[0].read_i(size);
							mode[1].write_i(size);
							decode(mode, bytes);

							s32 const src = gen_read_sx(mode[0]);

							m_psr &= ~PSR_F;
							if (src == s32(0x80000000) >> (32 - (size + 1) * 8))
							{
								m_psr |= PSR_F;
								gen_write(mode[1], src);
							}
							else
								gen_write(mode[1], std::abs(src));

							tex = mode[0].tea + mode[1].tea + ((src < 0) ? 9 : 8);
						}
						break;
					case 0xd:
						// COMi src,dst
						//      gen,gen
						//      read.i,write.i
						{
							mode[0].read_i(size);
							mode[1].write_i(size);
							decode(mode, bytes);

							u32 const src = gen_read(mode[0]);

							gen_write(mode[1], ~src);

							tex = mode[0].tea + mode[1].tea + 7;
						}
						break;
					case 0xe:
						// IBITi offset,base
						//       gen,gen
						//       read.i,regaddr
						{
							mode[0].read_i(size);
							mode[1].regaddr();
							decode(mode, bytes);

							s32 const offset = gen_read_sx(mode[0]);

							if (mode[1].type == REG)
							{
								if (BIT(m_r[mode[1].gen], offset & 31))
									m_psr |= PSR_F;
								else
									m_psr &= ~PSR_F;

								m_r[mode[1].gen] ^= (1U << (offset & 31));

								tex = mode[0].tea + 9;
							}
							else
							{
								u32 const byte_ea = ea(mode[1]) + (offset >> 3);
								u8 const byte = mem_read<u8>(ns32000::ST_ODT, byte_ea);

								if (BIT(byte, offset & 7))
									m_psr |= PSR_F;
								else
									m_psr &= ~PSR_F;

								mem_write<u8>(ns32000::ST_ODT, byte_ea, byte ^ (1U << (offset & 7)));

								tex = mode[0].tea + mode[1].tea + top(SIZE_B) * 2 + 17;
							}
						}
						break;
					case 0xf:
						// ADDPi src,dst
						//       gen,gen
						//       read.i,rmw.i
						{
							mode[0].read_i(size);
							mode[1].rmw_i(size);
							decode(mode, bytes);

							u32 const src1 = gen_read(mode[0]);
							u32 const src2 = gen_read(mode[1]);

							// binary coded decimal addition with carry
							// TODO: CHECK
							u32 dst = 0;
							bool carry = m_psr & PSR_C;
							unsigned const tcy = carry ? 18 : 16;
							for (unsigned digit = 0; digit < (size + 1) * 2; digit++)
							{
								unsigned sum = BIT(src1, digit * 4, 4) + BIT(src2, digit * 4, 4) + carry;

								if (sum > 9)
								{
									sum = sum - 10;
									carry = true;
								}
								else
									carry = false;

								dst |= sum << digit * 4;
							}

							if (carry)
								m_psr |= PSR_C;
							else
								m_psr &= ~PSR_C;

							gen_write(mode[1], dst);

							tex = mode[0].tea + mode[1].tea + tcy;
						}
						break;
					}
				}
				break;
			case 0xce:
				// format 7: xxxx xyyy yyoo ooii 1100 1110
				{
					u16 const opword = fetch<u16>(bytes);

					addr_mode mode[] = { addr_mode(BIT(opword, 11, 5)), addr_mode(BIT(opword, 6, 5)) };
					size_code const size = size_code(opword & 3);

					switch (BIT(opword, 2, 4))
					{
					case 0x0:
						// MOVMi block1,block2,length
						//       gen,gen,disp
						//       addr,addr
						{
							mode[0].addr();
							mode[1].addr();
							decode(mode, bytes);

							u32 block1 = ea(mode[0]);
							u32 block2 = ea(mode[1]);
							unsigned const num = displacement(bytes) / (size + 1) + 1;

							// TODO: aligned/unaligned transfers?
							for (unsigned i = 0; i < num; i++)
							{
								switch (size)
								{
								case SIZE_B: mem_write<u8>(ns32000::ST_ODT, block2, mem_read<u8>(ns32000::ST_ODT, block1)); break;
								case SIZE_W: mem_write<u16>(ns32000::ST_ODT, block2, mem_read<u16>(ns32000::ST_ODT, block1)); break;
								case SIZE_D: mem_write<u32>(ns32000::ST_ODT, block2, mem_read<u32>(ns32000::ST_ODT, block1)); break;
								default:
									// can't happen
									break;
								}

								block1 += (size + 1);
								block2 += (size + 1);
							}

							tex = mode[0].tea + mode[1].tea + (top(size, block1) + top(size, block2)) * num + 3 * num + 20;
						}
						break;
					case 0x1:
						// CMPMi block1,block2,length
						//       gen,gen,disp
						//       addr,addr
						{
							mode[0].addr();
							mode[1].addr();
							decode(mode, bytes);

							u32 block1 = ea(mode[0]);
							u32 block2 = ea(mode[1]);
							unsigned const num = displacement(bytes) / (size + 1) + 1;

							tex = mode[0].tea + mode[1].tea + 24;

							m_psr |= PSR_Z;
							m_psr &= ~(PSR_N | PSR_L);

							// TODO: aligned/unaligned transfers?
							for (unsigned i = 0; i < num; i++)
							{
								s32 int1 = 0;
								s32 int2 = 0;

								switch (size)
								{
								case SIZE_B:
									int1 = s8(mem_read<u8>(ns32000::ST_ODT, block1));
									int2 = s8(mem_read<u8>(ns32000::ST_ODT, block2));
									break;
								case SIZE_W:
									int1 = s16(mem_read<u16>(ns32000::ST_ODT, block1));
									int2 = s16(mem_read<u16>(ns32000::ST_ODT, block2));
									break;
								case SIZE_D:
									int1 = s32(mem_read<u32>(ns32000::ST_ODT, block1));
									int2 = s32(mem_read<u32>(ns32000::ST_ODT, block2));
									break;
								default:
									// can't happen
									break;
								}

								tex += top(size, block1) + top(size, block2) + 9;

								if (int1 != int2)
								{
									m_psr &= ~PSR_Z;
									if (int1 > int2)
										m_psr |= PSR_N;
									if (u32(int1) > u32(int2))
										m_psr |= PSR_L;

									break;
								}

								block1 += (size + 1);
								block2 += (size + 1);
							}
						}
						break;
					case 0x2:
						// INSSi src,base,offset,length
						//       gen,gen,imm
						//       read.i,regaddr
						{
							mode[0].read_i(size);
							mode[1].regaddr();
							decode(mode, bytes);

							u8 const imm = fetch<u8>(bytes);
							unsigned const offset = imm >> 5;
							u32 const mask = ((2ULL << (imm & 31)) - 1) << offset;

							u32 const src = gen_read(mode[0]);
							u32 const base = gen_read(mode[1]);

							gen_write(mode[1], (base & ~mask) | ((src << offset) & mask));

							// TODO: tcy 39-49
							tex = mode[0].tea + mode[1].tea + 39;
						}
						break;
					case 0x3:
						// EXTSi base,dst,offset,length
						//       gen,gen,imm
						//       regaddr,write.i
						{
							mode[0].regaddr();
							mode[1].write_i(size);
							decode(mode, bytes);

							u8 const imm = fetch<u8>(bytes);
							unsigned const offset = imm >> 5;
							u32 const mask = (2ULL << (imm & 31)) - 1;

							u32 const base = gen_read(mode[0]);
							u32 const dst = (base >> offset) & mask;

							gen_write(mode[1], dst);

							// TODO: tcy 26-36
							tex = mode[0].tea + mode[1].tea + 26;
						}
						break;
					case 0x4:
						// MOVXBW src,dst
						//        gen,gen
						//        read.B,write.W
						if (size == SIZE_B)
						{
							mode[0].read_i(size);
							mode[1].write_i(SIZE_W);
							decode(mode, bytes);

							u8 const src = gen_read(mode[0]);
							s16 const dst = s8(src);

							gen_write(mode[1], dst);

							tex = mode[0].tea + mode[1].tea + 6;
						}
						else
							interrupt(UND);
						break;
					case 0x5:
						// MOVZBW src,dst
						//        gen,gen
						//        read.B,write.W
						if (size == SIZE_B)
						{
							mode[0].read_i(size);
							mode[1].write_i(SIZE_W);
							decode(mode, bytes);

							u8 const src = gen_read(mode[0]);
							u16 const dst = src;

							gen_write(mode[1], dst);

							tex = mode[0].tea + mode[1].tea + 5;
						}
						else
							interrupt(UND);
						break;
					case 0x6:
						// MOVZiD src,dst
						//        gen,gen
						//        read.[BW],write.D
						if (size == SIZE_B || size == SIZE_W)
						{
							mode[0].read_i(size);
							mode[1].write_i(SIZE_D);
							decode(mode, bytes);

							u32 const src = gen_read(mode[0]);

							gen_write(mode[1], src);

							tex = mode[0].tea + mode[1].tea + 5;
						}
						else
							interrupt(UND);
						break;
					case 0x7:
						// MOVXiD src,dst
						//        gen,gen
						//        read.[BW],write.D
						if (size == SIZE_B || size == SIZE_W)
						{
							mode[0].read_i(size);
							mode[1].write_i(SIZE_D);
							decode(mode, bytes);

							u32 const src = gen_read(mode[0]);
							s32 const dst = (size == SIZE_W) ? s16(src) : s8(src);

							gen_write(mode[1], dst);

							tex = mode[0].tea + mode[1].tea + 6;
						}
						else
							interrupt(UND);
						break;
					case 0x8:
						// MULi src,dst
						//      gen,gen
						//      read.i,rmw.i
						{
							mode[0].read_i(size);
							mode[1].rmw_i(size);
							decode(mode, bytes);

							u32 const src1 = gen_read(mode[0]);
							u32 const src2 = gen_read(mode[1]);

							u32 const dst = src1 * src2;

							gen_write(mode[1], dst);

							tex = mode[0].tea + mode[1].tea + 15 + (size + 1) * 16; // 2+2 + 15 + 16 ==
						}
						break;
					case 0x9:
						// MEIi src,dst
						//      gen,gen
						//      read.i,rmw.2i
						{
							mode[0].read_i(size);
							mode[1].rmw_i(size);
							decode(mode, bytes);

							u32 const src1 = gen_read(mode[0]);
							u32 const src2 = gen_read(mode[1]);

							mode[1].rmw_i(size_code(size * 2 + 1));
							u64 const dst = mulu_32x32(src1, src2);

							if (mode[1].type == REG)
							{
								m_r[mode[1].gen ^ 0] = (m_r[mode[1].gen ^ 0] & ~size_mask[size]) | ((dst >> 0) & size_mask[size]);
								m_r[mode[1].gen ^ 1] = (m_r[mode[1].gen ^ 1] & ~size_mask[size]) | ((dst >> ((size + 1) * 8)) & size_mask[size]);
							}
							else
								// TODO: write high dword first
								gen_write(mode[1], dst);

							tex = mode[0].tea + mode[1].tea + 23 + (size + 1) * 16;
						}
						break;
					case 0xa:
						interrupt(UND);
						break;
					case 0xb:
						// DEIi src,dst
						//      gen,gen
						//      read.i,rmw.2i
						{
							mode[0].read_i(size);
							mode[1].rmw_i(size_code(size * 2 + 1));
							decode(mode, bytes);

							u32 const src1 = gen_read(mode[0]);
							if (src1)
							{
								u64 const src2 = (mode[1].type == REG)
									? (u64(m_r[mode[1].gen ^ 1] & size_mask[size]) << ((size + 1) * 8)) | (m_r[mode[1].gen ^ 0] & size_mask[size])
									: gen_read(mode[1]);

								u32 const quotient = src2 / src1;
								u32 const remainder = src2 % src1;

								if (mode[1].type == REG)
								{
									m_r[mode[1].gen ^ 0] = (m_r[mode[1].gen ^ 0] & ~size_mask[size]) | (remainder & size_mask[size]);
									m_r[mode[1].gen ^ 1] = (m_r[mode[1].gen ^ 1] & ~size_mask[size]) | (quotient & size_mask[size]);

									tex = mode[0].tea + 31 + (size + 1) * 16;
								}
								else
								{
									gen_write(mode[1], (u64(quotient) << ((size + 1) * 8)) | remainder);

									tex = mode[0].tea + mode[1].tea + 38 + (size + 1) * 16;
								}
							}
							else
								interrupt(DVZ);
						}
						break;
					case 0xc:
						// QUOi src,dst
						//      gen,gen
						//      read.i,rmw.i
						{
							mode[0].read_i(size);
							mode[1].rmw_i(size);
							decode(mode, bytes);

							s32 const src1 = gen_read_sx(mode[0]);
							if (src1)
							{
								s32 const src2 = gen_read_sx(mode[1]);

								s32 const dst = src2 / src1;

								gen_write(mode[1], dst);

								// TODO: tcy 49-55
								tex = mode[0].tea + mode[1].tea + 49 + (size + 1) * 16;
							}
							else
								interrupt(DVZ);
						}
						break;
					case 0xd:
						// REMi src,dst
						//      gen,gen
						//      read.i,rmw.i
						{
							mode[0].read_i(size);
							mode[1].rmw_i(size);
							decode(mode, bytes);

							s32 const src1 = gen_read_sx(mode[0]);
							if (src1)
							{
								s32 const src2 = gen_read_sx(mode[1]);

								s32 const dst = src2 % src1;

								gen_write(mode[1], dst);

								// TODO: tcy 57-62
								tex = mode[0].tea + mode[1].tea + 57 + (size + 1) * 16;
							}
							else
								interrupt(DVZ);
						}
						break;
					case 0xe:
						// MODi src,dst
						//      gen,gen
						//      read.i,rmw.i
						{
							mode[0].read_i(size);
							mode[1].rmw_i(size);
							decode(mode, bytes);

							s32 const src1 = gen_read_sx(mode[0]);
							if (src1)
							{
								s32 const src2 = gen_read_sx(mode[1]);

								s32 const dst = (src1 + (src2 % src1)) % src1;

								gen_write(mode[1], dst);

								// TODO: tcy 54-73
								tex = mode[0].tea + mode[1].tea + 54 + (size + 1) * 16;
							}
							else
								interrupt(DVZ);
						}
						break;
					case 0xf:
						// DIVi src,dst
						//      gen,gen
						//      read.i,rmw.i
						{
							mode[0].read_i(size);
							mode[1].rmw_i(size);
							decode(mode, bytes);

							s32 const src1 = gen_read_sx(mode[0]);
							if (src1)
							{
								s32 const src2 = gen_read_sx(mode[1]);

								s32 const quotient = src2 / src1;
								s32 const remainder = src2 % src1;

								if ((quotient < 0) && remainder)
									gen_write(mode[1], quotient - 1);
								else
									gen_write(mode[1], quotient);

								// TODO: tcy 58-68
								tex = mode[0].tea + mode[1].tea + 58 + (size + 1) * 16;
							}
							else
								interrupt(DVZ);
						}
						break;
					}
				}
				break;
			case 0x2e:
			case 0x6e:
			case 0xae:
			case 0xee:
				// format 8: xxxx xyyy yyrr roii oo10 1110
				{
					u16 const opword = fetch<u16>(bytes);

					addr_mode mode[] = { addr_mode(BIT(opword, 11, 5)), addr_mode(BIT(opword, 6, 5)) };
					unsigned const reg = BIT(opword, 3, 3);
					size_code const size = size_code(opword & 3);

					switch ((opword & 4) | BIT(opbyte, 6, 2))
					{
					case 0:
						// EXTi offset,base,dst,length
						//      reg,gen,gen,disp
						//          regaddr,write.i
						{
							mode[0].regaddr();
							mode[1].write_i(size);
							decode(mode, bytes);

							s32 const offset = m_r[reg];
							s32 const length = displacement(bytes);
							u32 const mask = (1U << length) - 1;

							if (mode[0].type == REG)
							{
								gen_write(mode[1], (m_r[mode[0].gen] >> (offset & 31)) & mask);

								// TODO: tcy 17-51
								tex = mode[0].tea + mode[1].tea + 17;
							}
							else
							{
								u32 const base_ea = ea(mode[0]) + (offset >> 3);
								u32 const base = mem_read<u32>(ns32000::ST_ODT, base_ea);

								gen_write(mode[1], (base >> (offset & 7)) & mask);

								// TODO: tcy 19-29
								tex = mode[0].tea + mode[1].tea + top(SIZE_D, base_ea) + 19;
							}
						}
						break;
					case 1:
						// CVTP offset,base,dst
						//      reg,gen,gen
						//          addr,write.D
						if (size == SIZE_D)
						{
							mode[0].addr();
							mode[1].write_i(size);
							decode(mode, bytes);

							s32 const offset = s32(m_r[reg]);
							u32 const base = ea(mode[0]);

							gen_write(mode[1], base * 8 + offset);

							tex = mode[0].tea + mode[1].tea + 7;
						}
						else
							interrupt(UND);
						break;
					case 2:
						// INSi offset,src,base,length
						//      reg,gen,gen,disp
						//          read.i,regaddr
						{
							mode[0].read_i(size);
							mode[1].regaddr();
							decode(mode, bytes);

							s32 const offset = m_r[reg];
							s32 const length = displacement(bytes);
							u32 const src = gen_read(mode[0]);

							if (mode[1].type == REG)
							{
								u32 const mask = ((1U << length) - 1) << (offset & 31);

								m_r[mode[1].gen] = (m_r[mode[1].gen] & ~mask) | ((src << (offset & 31)) & mask);

								// TODO: tcy 28-96
								tex = mode[0].tea + 28;
							}
							else
							{
								u32 const base_ea = ea(mode[1]) + (offset >> 3);
								u32 const base = mem_read<u32>(ns32000::ST_ODT, base_ea);
								u32 const mask = ((1U << length) - 1) << (offset & 7);

								mem_write<u32>(ns32000::ST_ODT, base_ea, (base & ~mask) | ((src << (offset & 7)) & mask));

								// TODO: tcy 29-39
								tex = mode[0].tea + mode[1].tea + top(SIZE_D, base_ea) * 2 + 29;
							}
						}
						break;
					case 3:
						// CHECKi dst,bounds,src
						//        reg,gen,gen
						//            addr,read.i
						{
							mode[0].addr();
							mode[1].read_i(size);
							decode(mode, bytes);

							u32 const bounds = ea(mode[0]);
							s32 const src = gen_read_sx(mode[1]);

							s32 lower = 0;
							s32 upper = 0;
							switch (size)
							{
							case SIZE_B:
								upper = s8(mem_read<u8>(ns32000::ST_ODT, bounds + 0));
								lower = s8(mem_read<u8>(ns32000::ST_ODT, bounds + 1));
								break;
							case SIZE_W:
								upper = s16(mem_read<u16>(ns32000::ST_ODT, bounds + 0));
								lower = s16(mem_read<u16>(ns32000::ST_ODT, bounds + 2));
								break;
							case SIZE_D:
								upper = s32(mem_read<u32>(ns32000::ST_ODT, bounds + 0));
								lower = s32(mem_read<u32>(ns32000::ST_ODT, bounds + 4));
								break;
							default:
								// can't happen
								break;
							}

							if (src >= lower && src <= upper)
							{
								m_psr &= ~PSR_F;

								tex = mode[0].tea + mode[1].tea + top(size, bounds) * 2 + 11;
							}
							else
							{
								m_psr |= PSR_F;

								tex = mode[0].tea + mode[1].tea + top(size, bounds) * 2 + ((src >= lower) ? 7 : 10);
							}

							// updating the destination when out of bounds
							// is undefined, but required by DB32016 firmware
							m_r[reg] = (src - lower) & size_mask[size];
						}
						break;
					case 4:
						// INDEXi accum,length,index
						//        reg,gen,gen
						//            read.i,read.i
						{
							mode[0].read_i(size);
							mode[1].read_i(size);
							decode(mode, bytes);

							u32 const length = gen_read(mode[0]);
							u32 const index = gen_read(mode[1]);

							m_r[reg] = m_r[reg] * (length + 1) + index;

							tex = mode[0].tea + mode[1].tea + 25 + (size + 1) * 16;
						}
						break;
					case 5:
						// FFSi base,offset
						//      gen,gen
						//      read.i,rmw.B
						{
							mode[0].read_i(size);
							mode[1].rmw_i(SIZE_B);
							decode(mode, bytes);

							u32 const base = gen_read(mode[0]);
							u32 offset = gen_read(mode[1]);
							unsigned const limit = (size + 1) * 8;

							m_psr |= PSR_F;
							while (offset < limit)
								if (BIT(base, offset))
								{
									m_psr &= ~PSR_F;
									break;
								}
								else
									offset++;

							gen_write(mode[1], offset & (limit - 1));

							// TODO: tcy 24-28
							tex = mode[0].tea + mode[1].tea + 24 + (size + 1) * 24;
						}
						break;
					case 6:
						// MOVSU/MOVUS src,dst
						//             gen,gen
						//             addr,addr
						if (!(m_psr & PSR_U))
						{
							if (reg == 1 || reg == 3)
							{
								mode[0].addr();
								mode[1].addr();
								decode(mode, bytes);

								switch (size)
								{
								case SIZE_B: mem_write<u8>(ns32000::ST_ODT, ea(mode[1]), mem_read<u8>(ns32000::ST_ODT, ea(mode[0]), reg == 3), reg == 1); break;
								case SIZE_W: mem_write<u16>(ns32000::ST_ODT, ea(mode[1]), mem_read<u16>(ns32000::ST_ODT, ea(mode[0]), reg == 3), reg == 1); break;
								case SIZE_D: mem_write<u32>(ns32000::ST_ODT, ea(mode[1]), mem_read<u32>(ns32000::ST_ODT, ea(mode[0]), reg == 3), reg == 1); break;
								default:
									// can't happen
									break;
								}

								tex = mode[0].tea + mode[1].tea + top(size) * 2 + 33;
							}
							else
								interrupt(UND);
						}
						else
							interrupt(ILL);
						break;
					}
				}
				break;
			case ns32000_slave_interface::FORMAT_9:
				// format 9: xxxx xyyy yyoo ofii 0011 1110
				if (m_cfg & CFG_F)
				{
					u16 const opword = fetch<u16>(bytes);

					addr_mode mode[] = { addr_mode(BIT(opword, 11, 5)), addr_mode(BIT(opword, 6, 5)) };
					size_code const size_f = BIT(opword, 2) ? SIZE_D : SIZE_Q;
					size_code const size = size_code(opword & 3);

					switch (BIT(opword, 3, 3))
					{
					case 0:
						// MOVif src,dst
						//       gen,gen
						//       read.i,write.f
						mode[0].read_i(size);
						mode[1].write_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 1:
						// LFSR src
						//      gen
						//      read.D
						mode[0].read_i(size);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 2:
						// MOVLF src,dst
						//       gen,gen
						//       read.L,write.F
						mode[0].read_f(SIZE_Q);
						mode[1].write_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 3:
						// MOVFL src,dst
						//       gen,gen
						//       read.F,write.L
						mode[0].read_f(SIZE_D);
						mode[1].write_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 4:
						// ROUNDfi src,dst
						//         gen,gen
						//         read.f,write.i
						mode[0].read_f(size_f);
						mode[1].write_i(size);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 5:
						// TRUNCfi src,dst
						//         gen,gen
						//         read.f,write.i
						mode[0].read_f(size_f);
						mode[1].write_i(size);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 6:
						// SFSR dst
						//      gen
						//      write.D
						mode[1].write_i(size);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 7:
						// FLOORfi src,dst
						//         gen,gen
						//         read.f,write.i
						mode[0].read_f(size_f);
						mode[1].write_i(size);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					}
				}
				else
					interrupt(UND);
				break;
			case 0x7e: // format 10
				interrupt(UND);
				break;
			case ns32000_slave_interface::FORMAT_11:
				// format 11: xxxx xyyy yyoo oo0f 1011 1110
				if (m_cfg & CFG_F)
				{
					u16 const opword = fetch<u16>(bytes);

					addr_mode mode[] = { addr_mode(BIT(opword, 11, 5)), addr_mode(BIT(opword, 6, 5)) };
					size_code const size_f = BIT(opword, 0) ? SIZE_D : SIZE_Q;

					switch (BIT(opword, 2, 4))
					{
					case 0x0:
						// ADDf src,dst
						//      gen,gen
						//      read.f,rmw.f
						mode[0].read_f(size_f);
						mode[1].rmw_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 0x1:
						// MOVf src,dst
						//      gen,gen
						//      read.f,write.f
						mode[0].read_f(size_f);
						mode[1].write_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 0x2:
						// CMPf src1,src2
						//      gen,gen
						//      read.f,read.f
						{
							mode[0].read_f(size_f);
							mode[1].read_f(size_f);
							decode(mode, bytes);

							u16 const status = slave(opbyte, opword, mode[0], mode[1]);
							if (!(status & ns32000_slave_interface::SLAVE_Q))
							{
								m_psr &= ~(PSR_N | PSR_Z | PSR_L);
								m_psr |= status & (ns32000_slave_interface::SLAVE_N | ns32000_slave_interface::SLAVE_Z | ns32000_slave_interface::SLAVE_L);
							}
							else
								interrupt(SLV);
						}
						break;
					case 0x3:
						// Trap(SLAVE)
						// not defined; treat like CMPf
						mode[0].read_f(size_f);
						mode[1].read_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 0x4:
						// SUBf src,dst
						//      gen,gen
						//      read.f,rmw.f
						mode[0].read_f(size_f);
						mode[1].rmw_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 0x5:
						// NEGf src,dst
						//      gen,gen
						//      read.f,write.f
						mode[0].read_f(size_f);
						mode[1].write_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 0x8:
						// DIVf src,dst
						//      gen,gen
						//      read.f,rmw.f
						mode[0].read_f(size_f);
						mode[1].rmw_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 0x9:
						// Trap(SLAVE)
						// not defined; treat like MOVf
						mode[0].read_f(size_f);
						mode[1].write_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 0xc:
						// MULf src,dst
						//      gen,gen
						//      read.f,rmw.f
						mode[0].read_f(size_f);
						mode[1].rmw_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 0xd:
						// ABSf src,dst
						//      gen,gen
						//      read.f,write.f
						mode[0].read_f(size_f);
						mode[1].write_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					}
				}
				else
					interrupt(UND);
				break;
			case ns32000_slave_interface::FORMAT_12:
				// format 12: xxxx xyyy yyoo oo0f 1111 1110
				if ((m_cfg & CFG_F) && type() == NS32332)
				{
					u16 const opword = fetch<u16>(bytes);

					addr_mode mode[] = { addr_mode(BIT(opword, 11, 5)), addr_mode(BIT(opword, 6, 5)) };
					size_code const size_f = BIT(opword, 0) ? SIZE_D : SIZE_Q;

					switch (BIT(opword, 2, 4))
					{
					case 0x2:
						// POLYf src,dst
						//       gen,gen
						//       read.f,read.f
						mode[0].read_f(size_f);
						mode[1].read_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 0x3:
						// DOTf src,dst
						//      gen,gen
						//      read.f,read.f
						mode[0].read_f(size_f);
						mode[1].read_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 0x4:
						// SCALBf src,dst
						//        gen,gen
						//        read.f,rmw.f
						mode[0].read_f(size_f);
						mode[1].rmw_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 0x5:
						// LOGBf src,dst
						//       gen,gen
						//       read.f,write.f
						mode[0].read_f(size_f);
						mode[1].write_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 0x0: // REMf
					case 0x8: // Trap(SLV)
					case 0xc: // ATAN2f
						// not defined; treat like ADDf
						mode[0].read_f(size_f);
						mode[1].rmw_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 0x1: // SQRTf
					case 0x9: // Trap(SLV)
					case 0xd: // SICOSf
						// not defined; treat like MOVf
						mode[0].read_f(size_f);
						mode[1].write_f(size_f);
						decode(mode, bytes);

						if (slave(opbyte, opword, mode[0], mode[1]))
							interrupt(SLV);
						break;
					case 0x6: // Trap(UND)
					case 0x7: // Trap(UND)
					case 0xa: // Trap(UND)
					case 0xb: // Trap(UND)
					case 0xe: // Trap(UND)
					case 0xf: // Trap(UND)
						interrupt(UND);
						break;
					}
				}
				else
					interrupt(UND);
				break;
			case 0x9e: // format 13
				interrupt(UND);
				break;
			case ns32000_slave_interface::FORMAT_14:
				// format 14: xxxx xsss s0oo ooii 0001 1110
				if (!(m_psr & PSR_U))
				{
					if (m_cfg & CFG_M)
					{
						u16 const opword = fetch<u16>(bytes);

						addr_mode mode[] = { addr_mode(BIT(opword, 11, 5)), addr_mode(0x13) };

						//unsigned const quick = BIT(opword, 7, 4);
						size_code const size = size_code(opword & 3);

						switch (BIT(opword, 2, 4))
						{
						case 0:
							// RDVAL loc
							//       gen
							//       addr
							{
								mode[0].addr();
								decode(mode, bytes);

								u16 const status = slave(opbyte, opword, mode[0], mode[1]);
								if (!(status & ns32000_slave_interface::SLAVE_Q))
								{
									if (status & ns32000_slave_interface::SLAVE_F)
										m_psr |= PSR_F;
									else
										m_psr &= ~PSR_F;
								}
								else
									interrupt(SLV);

								tex = mode[0].tea + top(SIZE_B) + 21;
							}
							break;
						case 1:
							// WRVAL loc
							//       gen
							//       addr
							{
								mode[0].addr();
								decode(mode, bytes);

								u16 const status = slave(opbyte, opword, mode[0], mode[1]);
								if (!(status & ns32000_slave_interface::SLAVE_Q))
								{
									if (status & ns32000_slave_interface::SLAVE_F)
										m_psr |= PSR_F;
									else
										m_psr &= ~PSR_F;
								}
								else
									interrupt(SLV);

								tex = mode[0].tea + top(SIZE_B) + 21;
							}
							break;
						case 2:
							// LMR mmureg,src
							//     short,gen
							//           read.D
							mode[0].read_i(size);
							decode(mode, bytes);

							if (slave(opbyte, opword, mode[0], mode[1]))
								interrupt(SLV);

							tex = mode[0].tea + top(size);
							break;
						case 3:
							// SMR mmureg,dst
							//     short,gen
							//           write.D
							mode[0].write_i(size);
							decode(mode, bytes);

							if (slave(opbyte, opword, mode[1], mode[0]))
								interrupt(SLV);

							tex = mode[0].tea + top(size);
							break;
						case 9:
							if (type() == NS32532)
							{
								// CINV options,src
								//      short,gen
								//            read.D
								mode[0].read_i(size);
								decode(mode, bytes);

								if (slave(opbyte, opword, mode[0], mode[1]))
									interrupt(SLV);

								// TODO: tex
							}
							else
								interrupt(UND);
							break;
						default:
							interrupt(UND);
							break;
						}
					}
					else
						interrupt(UND);
				}
				else
					interrupt(ILL);
				break;
			case 0x16: // format 15.0
			case 0x36: // format 15.1
			case 0xb6: // format 15.5
				// TODO: custom coprocessor
				break;
			case 0x5e: // format 16
			case 0xde: // format 17
			case 0x8e: // format 18
			case 0x06:
			case 0x26:
			case 0x46:
			case 0x66:
			case 0x86:
			case 0xa6:
			case 0xc6:
			case 0xe6:
				// format 19
				interrupt(UND);
				break;
			}

			if (m_sequential)
				m_pc += bytes;

			// trace trap
			if (m_psr & PSR_P)
				interrupt(TRC);

			m_icount -= tex;
		}
		catch (ns32000_delay const &)
		{
			// HACK: approximate handling /RDY by restarting the instruction;
			// this approach can easily result in repeated incorrect memory
			// accesses, but is sufficient to support pc532 SCSI pseudo-DMA.

			// restore state
			SP() = m_ssp;
			m_psr = m_sps;

			// burn a cycle
			m_icount -= 1;
		}
		catch (ns32000_abort const &)
		{
			try
			{
				interrupt(ABT);
			}
			catch (ns32000_abort const &)
			{
				// this shouldn't happen; probably indicates supervisor stack overflow (stuck interrupt?)
					stopped("abort during abort entry 0x%08x\n", m_pc);
			}
		}
	}
}


// coma flotante (NS32081) hecha con la del procesador anfitrion
u16 Ns32016::slave (u8 opbyte, u16 w, addr_mode a, addr_mode b)
{
    const auto get = [this] (const addr_mode& m) { if (m.type == REG && m.slave) return m.size == SIZE_Q ? (u64) m_f[m.gen & 6] | (u64) m_f[(m.gen & 6) + 1] << 32 : (u64) m_f[m.gen & 7]; return gen_read (m); };
    const auto put = [this] (const addr_mode& m, u64 v) { if (m.type == REG && m.slave) { if (m.size == SIZE_Q) { m_f[m.gen & 6] = (u32) v; m_f[(m.gen & 6) + 1] = (u32) (v >> 32); } else m_f[m.gen & 7] = (u32) v; } else gen_write (m, v); };
    const auto real = [] (u64 v, size_code s) { return s == SIZE_Q ? std::bit_cast<double> (v) : (double) std::bit_cast<float> ((u32) v); }; const auto raw = [] (double v, size_code s) { return s == SIZE_Q ? std::bit_cast<u64> (v) : (u64) std::bit_cast<u32> ((float) v); };
    const auto whole = [] (u64 v, size_code s) { return s == SIZE_B ? (double) (s8) v : s == SIZE_W ? (double) (s16) v : (double) (s32) v; }; m_icount -= 40;
    if (opbyte == 0x3e) switch (BIT (w, 3, 3))
    {
        case 0: put (b, raw (whole (gen_read (a), a.size), b.size)); return 0; case 1: m_fsr = (u32) gen_read (a); return 0; case 2: put (b, raw (real (get (a), SIZE_Q), SIZE_D)); return 0; case 3: put (b, raw (real (get (a), SIZE_D), SIZE_Q)); return 0;
        case 4: gen_write (b, (u64) (s64) std::nearbyint (real (get (a), a.size))); return 0; case 5: gen_write (b, (u64) (s64) std::trunc (real (get (a), a.size))); return 0; case 6: gen_write (b, m_fsr); return 0; default: gen_write (b, (u64) (s64) std::floor (real (get (a), a.size))); return 0;
    }
    if (opbyte != 0xbe) return 1; const double x = real (get (a), a.size);
    switch (BIT (w, 2, 4))
    {
        case 0: put (b, raw (real (get (b), b.size) + x, b.size)); return 0; case 1: put (b, get (a)); return 0; case 2: { const double y = real (get (b), b.size); return (u16) (x == y ? 0x40 : x > y ? 0x80 : 0); } case 4: put (b, raw (real (get (b), b.size) - x, b.size)); return 0; case 5: put (b, raw (-x, b.size)); return 0;
        case 8: { if (x == 0) { m_fsr = (m_fsr & ~7u) | 3; return 1; } put (b, raw (real (get (b), b.size) / x, b.size)); return 0; } case 12: put (b, raw (real (get (b), b.size) * x, b.size)); return 0; case 13: put (b, raw (std::abs (x), b.size)); return 0; default: return 1;
    }
}
}
