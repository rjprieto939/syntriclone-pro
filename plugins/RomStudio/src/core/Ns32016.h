// license:BSD-3-Clause
// copyright-holders:Patrick Mackinlay
// NS32016 suelto: el nucleo ns32000 de MAME sin sus clases de sistema, sin MMU ni FPU (bus de 24 bits)
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <functional>
#include <utility>
namespace ns32
{
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t; using s8 = int8_t; using s16 = int16_t; using s32 = int32_t; using s64 = int64_t;
namespace ns32000
{
	enum st_mask : unsigned
	{
		ST_ICI =  0x0, // bus idle (CPU busy)
		ST_ICW =  0x1, // bus idle (CPU wait)
		ST_ISE =  0x3, // bus idle (slave execution)
		ST_IAM =  0x4, // interrupt acknowledge, master
		ST_IAC =  0x5, // interrupt acknowledge, cascaded
		ST_EIM =  0x6, // end of interrupt, master
		ST_EIC =  0x7, // end of interrupt, cascaded
		ST_SIF =  0x8, // sequential instruction fetch
		ST_NIF =  0x9, // non-sequential instruction fetch
		ST_ODT =  0xa, // operand data transfer
		ST_RMW =  0xb, // read RMW operand
		ST_EAR =  0xc, // effective address read
		ST_SOP =  0xd, // slave operand
		ST_SST =  0xe, // slave status
		ST_SID =  0xf, // slave ID

		ST_PT1 =  0xd, // access pte1 by MMU (32532)
		ST_PT2 =  0xe, // access pte2 by MMU (32532)
		ST_SLV = 0x10, // slave access ST4 (32532)
	};
}


class Ns32016
{
public:
    // paginas de 64 KB de memoria directa; lo demas pasa por read8/write8
    std::array<u8*, 256> page {}; std::array<bool, 256> writable {}; std::function<u8 (u32)> read8; std::function<void (u32, u8)> write8; std::function<void (u32)> trace; std::function<void (u32, int)> trapped;
    void reset(); int run (int cycles) { m_icount = cycles; execute_run(); return cycles - m_icount; } void irq (bool on) { if (on) m_wait = false; m_int_line = on; } void nmi() { m_wait = false; m_nmi_line = true; } bool waiting() const { return m_wait; }
    int m_icount = 0;
	enum addr_mode_type : unsigned
	{
		IMM, // immediate
		REG, // register
		MEM, // memory space
		REL, // memory relative
		EXT, // external
		TOS, // top of stack
	};
	enum access_class : unsigned
	{
		NONE,
		READ,
		WRITE,
		RMW,
		ADDR,
		REGADDR,
	};
	enum size_code : unsigned
	{
		SIZE_B = 0,
		SIZE_W = 1,
		SIZE_D = 3,
		SIZE_Q = 7,
	};

	// Time needed to read or write a memory operand: the first bus cycle
	// costs 3 (4 with address translation), each additional one 4 (5).
	// The number of bus cycles depends on the bus width of the device,
	// the operand size, and operand alignment.
	unsigned top(size_code const size, u32 const address = 0) const
	{
		unsigned const tmmu = 0;
		unsigned const bytes = size + 1;
		unsigned const bpt = 2U;

		// number of bus cycles required for the transfer
		unsigned const n = (bytes + (address & (bpt - 1)) + (bpt - 1)) >> 1;

		return 3 + (n - 1) * 4 + n * tmmu;
	}

	struct addr_mode
	{
		addr_mode(unsigned gen)
			: gen(gen)
			, access(NONE)
			, slave(false)
			, base(0)
			, disp(0)
			, imm(0)
			, tea(0)
		{};

		void read_i(size_code code)  { access = READ;    size = code; }
		void read_f(size_code code)  { access = READ;    size = code; slave = true; }
		void write_i(size_code code) { access = WRITE;   size = code; }
		void write_f(size_code code) { access = WRITE;   size = code; slave = true; }
		void rmw_i(size_code code)   { access = RMW;     size = code; }
		void rmw_f(size_code code)   { access = RMW;     size = code; slave = true; }
		void addr()                  { access = ADDR;    size = SIZE_D; }
		void regaddr()               { access = REGADDR; size = SIZE_D; }

		unsigned gen;
		addr_mode_type type;
		access_class access;
		size_code size;
		bool slave;
		u32 base;
		u32 disp;
		u64 imm;
		unsigned tea;
	};


    u32 m_cfg = 0, m_ssp = 0; u16 m_sps = 0; u32 m_pc = 0, m_sb = 0, m_fp = 0, m_sp1 = 0, m_sp0 = 0, m_intbase = 0; u16 m_psr = 0, m_mod = 0; u32 m_r[8] {}, m_f[8] {}, m_fsr = 0; bool m_nmi_line = false, m_int_line = false, m_wait = false, m_sequential = false, m_ready = true;
private:
    static constexpr bool m_cg16 = false; static constexpr u32 m_address_mask = 0xffffff; void execute_run();
    template <typename T> T mem_read (unsigned st, u32 address, bool user = false, bool pfs = false); template <typename T> void mem_write (unsigned st, u32 address, u64 data, bool user = false);
    template <typename T> T fetch (unsigned& bytes); s32 displacement (unsigned& bytes); void decode (addr_mode* mode, unsigned& bytes); u32 ea (addr_mode const mode); u64 gen_read (addr_mode mode); s64 gen_read_sx (addr_mode mode); void gen_write (addr_mode mode, u64 data); u32& SP(); u32& SP (bool user); u32 PSR_MSK() { return 0x0fe7; }
    bool condition (unsigned const cc); void interrupt (unsigned const type); void lpr (unsigned reg, addr_mode const mode, bool user, unsigned& tex); void spr (unsigned reg, addr_mode const mode, bool user, unsigned& tex); void bpu_window (bool) {} u16 slave (u8, u16, addr_mode, addr_mode);
};
}
