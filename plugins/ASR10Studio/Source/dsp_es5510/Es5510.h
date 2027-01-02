// license:BSD-3-Clause
// copyright-holders:Christian Brunschen
/***************************************************************************************
 *   Ensoniq ES5510 (ESP) - adaptado de MAME (src/devices/cpu/es5510, BSD-3-Clause, autor original
 *   Christian Brunschen) para ASR10-Studio: sin marco de dispositivos de MAME.
 ***************************************************************************************/
#pragma once
#include "core/StateIO.h"
#include <cstdint>
#include <memory>
#include <vector>
#include <algorithm>

namespace asr10
{
class Es5510 {
public:
	// TODO : Not verified, Most of games are using 128KB DRAM.
	static constexpr uint32_t DRAM_SIZE = (1<<20);
	static constexpr uint32_t DRAM_MASK = (DRAM_SIZE-1);

	Es5510();
	void reset() { device_reset(); }
	/** Ejecuta instrucciones del DSP (una muestra = 160 instrucciones). */
	void run (int cycles) { icount = cycles; execute_run(); }
	bool isHalted() const { return state == STATE_HALTED; }

	uint8_t host_r(uint32_t offset);
	void host_w(uint32_t offset, uint8_t data);

	int16_t ser_r(int offset);
	void ser_w(int offset, int16_t data);

	enum line_t {
		ES5510_HALT = 0
	};

	enum state_t {
		STATE_RUNNING = 0,
		STATE_HALTED = 1
	};

	struct alu_op_t {
		int operands;
		const char * const opcode;
	};

	enum op_src_dst_t {
		SRC_DST_REG =   1 << 0,
		SRC_DST_DELAY = 1 << 1,
		SRC_DST_BOTH =  (1 << 0) | (1 << 1)
	};

	struct op_select_t {
		const op_src_dst_t alu_src;
		const op_src_dst_t alu_dst;
		const op_src_dst_t mac_src;
		const op_src_dst_t mac_dst;
	};

	enum ram_control_access_t {
		RAM_CONTROL_DELAY = 0,
		RAM_CONTROL_TABLE_A,
		RAM_CONTROL_TABLE_B,
		RAM_CONTROL_IO
	};

	enum ram_cycle_t {
		RAM_CYCLE_READ = 0,
		RAM_CYCLE_WRITE = 1,
		RAM_CYCLE_DUMP_FIFO = 2
	};

	struct ram_control_t {
		ram_cycle_t cycle;
		ram_control_access_t access;
	};

	static const alu_op_t ALU_OPS[16];
	static const op_select_t OPERAND_SELECT[16];
	static const ram_control_t RAM_CONTROL[8];

	struct alu_t {
		uint8_t aReg;
		uint8_t bReg;
		op_src_dst_t src;
		op_src_dst_t dst;
		uint8_t op;
		int32_t aValue;
		int32_t bValue;
		int32_t result;
		bool update_ccr;
		bool write_result;
	};

	struct mulacc_t {
		uint8_t cReg;
		uint8_t dReg;
		op_src_dst_t src;
		op_src_dst_t dst;
		bool accumulate;
		int32_t cValue;
		int32_t dValue;
		int64_t product;
		int64_t result;
		bool write_result;
	};

	struct ram_t {
		int32_t address;     // up to 20 bits, left-justified within the right 24 bits of the 32-bit word
		bool io;           // I/O space, rather than delay line memory
		ram_cycle_t cycle; // cycle type
	};

	// direct access to the 'HALT' pin - not just through the
	void set_HALT(bool halt) { halt_asserted = halt; }
	bool get_HALT() { return halt_asserted; }

	void run_once();
	// (ASR10-Studio) ejecucion repartida en el tiempo: el contador de programa que ve el 68000 es el real
	void startFrame();          // empieza la trama de una muestra (primera instruccion)
	int stepFrame (int n);      // hasta n instrucciones mas; devuelve cuantas ejecuto (0 = trama terminada)
	void finishFrame();         // termina la trama

	// for testing purposes
	uint64_t &_instr(int pc) { return instr[pc % 160]; }
public:
	uint64_t instrAt (int pc) const { return instr[pc % 160]; }
	int32_t gprAt (int r) const { return gpr[r % 0xc0]; }
	// (ASR10-Studio) un programa cargado, sin la memoria de retardo: para usar el chip fuera de la maquina (los efectos de la MPC HYBRID)
	struct Program { uint64_t instr[160]; int32_t gpr[0xc0]; int32_t shift, dlength, abase, bbase, sigreg, ccr, cmr, gprLatch, dilLatch, dolLatch, dadrLatch, ramSel; uint64_t instrLatch; };
	Program program() const;
	void program (const Program&);
	void rest();      // parado y con la tuberia vacia
	std::vector<int16_t> memory() const { return { &dram[0], &dram[0] + words() }; }      // con las tablas que pone el sistema
	void memory (const std::vector<int16_t>& m) { for (size_t i = 0; i < m.size() && i < (size_t) DRAM_SIZE; ++i) dram[i] = m[i]; }
	int words() const { const int s = memshift < 4 ? 4 : memshift; return 1 << (24 - s); }
	int delayWords() const { return std::min (words(), (int) ((dlength + memincrement) >> memshift)); }
	void wipe() { for (int i = 0; i < delayWords(); ++i) dram[i] = 0; }      // solo la memoria de retardo, no las tablas
	void setGpr (int r, int32_t v) { gpr[r % 0xc0] = v & 0xffffff; }

	int16_t &_dram(int addr) { return dram[addr & DRAM_MASK]; }

	// publicly visible for testing purposes
	int32_t read_reg(uint8_t reg);
	void write_reg(uint8_t reg, int32_t value);
	void write_to_dol(int32_t value);

public:
	void serialize (asr10::StateIO& s)
	{
		s.tag (0x45535020);
		s.all (icount, halt_asserted, pc, state, ser0r, ser0l, ser1r, ser1l, ser2r, ser2l, ser3r, ser3l, machl, mac_overflow, dil,
		       memsiz, memmask, memincrement, memshift, dlength, abase, bbase, dbase, sigreg, mulshift, ccr, cmr, dol, dol_count,
		       dol_latch, dil_latch, dadr_latch, gpr_latch, instr_latch, ram_sel, host_control, host_serial, alu, mulacc, ram, ram_p, ram_pp);
		s.bytes (gpr.get(), 0xc0 * sizeof (int32_t));
		s.bytes (instr.get(), 160 * sizeof (uint64_t));
		s.bytes (dram.get(), DRAM_SIZE * sizeof (int16_t));
	}

public:  // (en MAME era protected)
	void device_start();
	void device_reset();
	void execute_run();
	void execute_set_input(int linenum, int state);

	int32_t alu_operation(uint8_t op, int32_t aValue, int32_t bValue, uint8_t &flags);
	void alu_operation_end();

private:
	int icount;
	bool halt_asserted;
	uint8_t pc;
	state_t state;
	std::unique_ptr<int32_t[]> gpr;
	int16_t ser0r;
	int16_t ser0l;
	int16_t ser1r;
	int16_t ser1l;
	int16_t ser2r;
	int16_t ser2l;
	int16_t ser3r;
	int16_t ser3l;
	int64_t machl;        // 48 bits, right justified and sign extended
	bool mac_overflow;  // whether reading the MAC register should return a saturated replacement value
	int16_t dil;
	int32_t memsiz;
	int32_t memmask;
	int32_t memincrement;
	int8_t memshift;
	int32_t dlength;
	int32_t abase;
	int32_t bbase;
	int32_t dbase;
	int32_t sigreg;
	int mulshift;
	int8_t ccr;           // really, 5 bits, left justified
	int8_t cmr;           // really, 6 bits, left justified
	int16_t dol[2];
	int dol_count;

	std::unique_ptr<uint64_t[]> instr;
	std::unique_ptr<int16_t[]> dram;


	// TODO : Masked address?
	int16_t dram_r(int addr) { return dram[addr & DRAM_MASK]; }
	void dram_w(int addr, int16_t data) { dram[addr & DRAM_MASK] = data; }

	// latch registers for host interaction
	int32_t  dol_latch;     // 24 bits
	int32_t  dil_latch;     // 24 bits
	uint32_t dadr_latch;    // 24 bits
	int32_t  gpr_latch;     // 24 bits, holding up to 20 address bits, left justified
	uint64_t instr_latch;   // 48 bits, right justified
	uint8_t  ram_sel;       // effectively a boolean
	uint8_t  host_control;  // ESP state / host control register
	uint8_t  host_serial;   // serial I/O format and control

	// currently executing instruction(s)
	alu_t alu;
	mulacc_t mulacc;
	ram_t ram, ram_p, ram_pp; // ram operations for cycles N, N-1 and N-2
};
}
