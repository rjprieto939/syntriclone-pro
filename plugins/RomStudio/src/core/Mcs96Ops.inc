// Instrucciones del 8096/8097. Generado con mcs96make.py a partir de mcs96ops.lst de MAME.
// license:BSD-3-Clause
// copyright-holders:Olivier Galibert
void Mcs96::skip_immed_1b_full()
{
	OP1 = read_pc();
	next(4);
}

void Mcs96::clr_direct_1w_full()
{
	OP1 = read_pc();
	set_nz16(0);
	reg_w16(OP1, 0x0000);
	next(4);
}

void Mcs96::not_direct_1w_full()
{
	OP1 = read_pc();
	TMP = ~reg_r16(OP1);
	set_nz16(TMP);
	reg_w16(OP1, TMP);
	next(4);
}

void Mcs96::neg_direct_1w_full()
{
	OP1 = read_pc();
	TMP = reg_r16(OP1);
	reg_w16(OP1, do_sub(0, TMP));
	next(4);
}

void Mcs96::xch_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
}

void Mcs96::dec_direct_1w_full()
{
	OP1 = read_pc();
	TMP = reg_r16(OP1);
	reg_w16(OP1, do_sub(TMP, 1));
	next(4);
}

void Mcs96::ext_direct_1w_full()
{
	OP1 = read_pc();
	OP1 &= 0xfc;
	TMP = int16_t(reg_r16(OP1));
	set_nz16(TMP);
	reg_w16(OP1+2, TMP >> 16);
	next(4);
}

void Mcs96::inc_direct_1w_full()
{
	OP1 = read_pc();
	TMP = reg_r16(OP1);
	reg_w16(OP1, do_add(TMP, 1));
	next(4);
}

void Mcs96::shr_immed_or_reg_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	if(OP1 >= 0x10) {
		OP1 = reg_r8(OP1) & 0x1f;
	}
	TMP = reg_r16(OP2);
	TMP = shift(TMP, 16, OP1, shift_type::LOGICAL_RIGHT);
	reg_w16(OP2, TMP);
	next(OP1 ? 7+OP1 : 8);
}

void Mcs96::shl_immed_or_reg_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	if(OP1 >= 0x10) {
		OP1 = reg_r8(OP1) & 0x1f;
	}
	TMP = reg_r16(OP2);
	TMP = shift(TMP, 16, OP1, shift_type::LEFT);
	reg_w16(OP2, TMP);
	next(OP1 ? 7+OP1 : 8);
}

void Mcs96::shra_immed_or_reg_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	if(OP1 >= 0x10) {
		OP1 = reg_r8(OP1) & 0x1f;
	}
	TMP = reg_r16(OP2);
	TMP = shift(TMP, 16, OP1, shift_type::ARITHMETIC_RIGHT);
	reg_w16(OP2, TMP);
	next(OP1 ? 7+OP1 : 8);
}

void Mcs96::shrl_immed_or_reg_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	if(OP1 >= 0x10) {
		OP1 = reg_r8(OP1) & 0x1f;
	}
	OP2 &= 0xfc;
	TMP = reg_r16(OP2);
	TMP |= uint32_t(reg_r16(OP2+2)) << 16;
	TMP = shift(TMP, 32, OP1, shift_type::LOGICAL_RIGHT);
	reg_w16(OP2, TMP);
	reg_w16(OP2+2, TMP >> 16);
	next(OP1 ? 7+OP1 : 8);
}

void Mcs96::shll_immed_or_reg_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	if(OP1 >= 0x10) {
		OP1 = reg_r8(OP1) & 0x1f;
	}
	OP2 &= 0xfc;
	TMP = reg_r16(OP2);
	TMP |= uint32_t(reg_r16(OP2+2)) << 16;
	TMP = shift(TMP, 32, OP1, shift_type::LEFT);
	reg_w16(OP2, TMP);
	reg_w16(OP2+2, TMP >> 16);
	next(OP1 ? 7+OP1 : 8);
}

void Mcs96::shral_immed_or_reg_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	if(OP1 >= 0x10) {
		OP1 = reg_r8(OP1) & 0x1f;
	}
	OP2 &= 0xfc;
	TMP = reg_r16(OP2);
	TMP |= uint32_t(reg_r16(OP2+2)) << 16;
	TMP = shift(TMP, 32, OP1, shift_type::ARITHMETIC_RIGHT);
	reg_w16(OP2, TMP);
	reg_w16(OP2+2, TMP >> 16);
	next(OP1 ? 7+OP1 : 8);
}

void Mcs96::norml_direct_2e_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP2 &= 0xfc;
	TMP = reg_r16(OP2);
	TMP |= uint32_t(reg_r16(OP2+2)) << 16;
	for(OP3 = 0; OP3 < 31 && int32_t(TMP) >= 0; OP3++)
		TMP <<= 1;
	PSW &= ~(F_Z|F_N|F_C);
	if(!TMP)
		PSW |= F_Z;
	reg_w8(OP1, OP3);
	reg_w16(OP2, TMP);
	reg_w16(OP2+2, TMP >> 16);
	next(11+OP3);
}

void Mcs96::clrb_direct_1b_full()
{
	OP1 = read_pc();
	set_nz8(0);
	reg_w8(OP1, 0x00);
	next(4);
}

void Mcs96::notb_direct_1b_full()
{
	OP1 = read_pc();
	TMP = ~reg_r8(OP1);
	set_nz8(TMP);
	reg_w8(OP1, TMP);
	next(4);
}

void Mcs96::negb_direct_1b_full()
{
	OP1 = read_pc();
	TMP = reg_r8(OP1);
	reg_w8(OP1, do_subb(0, TMP));
	next(4);
}

void Mcs96::xchb_direct_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
}

void Mcs96::decb_direct_1b_full()
{
	OP1 = read_pc();
	TMP = reg_r8(OP1);
	reg_w8(OP1, do_subb(TMP, 1));
	next(4);
}

void Mcs96::extb_direct_1b_full()
{
	OP1 = read_pc();
	OP1 &= 0xfe;
	TMP = int8_t(reg_r8(OP1));
	set_nz8(TMP);
	reg_w16(OP1, TMP);
	next(4);
}

void Mcs96::incb_direct_1b_full()
{
	OP1 = read_pc();
	TMP = reg_r8(OP1);
	reg_w8(OP1, do_addb(TMP, 1));
	next(4);
}

void Mcs96::shrb_immed_or_reg_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	if(OP1 >= 0x10) {
		OP1 = reg_r8(OP1) & 0x1f;
	}
	TMP = reg_r8(OP2);
	TMP = shift(TMP, 8, OP1, shift_type::LOGICAL_RIGHT);
	reg_w8(OP2, TMP);
	next(OP1 ? 7+OP1 : 8);
}

void Mcs96::shlb_immed_or_reg_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	if(OP1 >= 0x10) {
		OP1 = reg_r8(OP1) & 0x1f;
	}
	TMP = reg_r8(OP2);
	TMP = shift(TMP, 8, OP1, shift_type::LEFT);
	reg_w8(OP2, TMP);
	next(OP1 ? 7+OP1 : 8);
}

void Mcs96::shrab_immed_or_reg_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	if(OP1 >= 0x10) {
		OP1 = reg_r8(OP1) & 0x1f;
	}
	TMP = reg_r8(OP2);
	TMP = shift(TMP, 8, OP1, shift_type::ARITHMETIC_RIGHT);
	reg_w8(OP2, TMP);
	next(OP1 ? 7+OP1 : 8);
}

void Mcs96::sjmp_rel11_full()
{
	OP1 = read_pc();
	OP1 = OP1 | ((inst_state & 7) << 8);
	if(OP1 & 0x400)
		OP1 |= 0xfc00;
	PC += OP1;
	next(8);
}

void Mcs96::scall_rel11_full()
{
	OP1 = read_pc();
	OP1 = OP1 | ((inst_state & 7) << 8);
	if(OP1 & 0x400)
		OP1 |= 0xfc00;
	TMP = reg_r16(0x18);
	TMP -= 2;
	reg_w16(0x18, TMP);
	any_w16(TMP, PC);
	PC += OP1;
	next(13); // real is 13/16 depending on sp's position
}

void Mcs96::jbc_brrel8_full()
{
	OP2 = read_pc();
	OP1 = int8_t(read_pc());
	TMP = reg_r8(OP2);
	if(!((TMP >> (inst_state & 7)) & 1)) {
		PC += OP1;
		next(9);
	} else {
		next(5);
	}
}

void Mcs96::jbs_brrel8_full()
{
	OP2 = read_pc();
	OP1 = int8_t(read_pc());
	TMP = reg_r8(OP2);
	if((TMP >> (inst_state & 7)) & 1) {
		PC += OP1;
		next(9);
	} else {
		next(5);
	}
}

void Mcs96::and_direct_3w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = reg_r16(OP1);
	TMP &= reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP3, TMP);
	next(5);
}

void Mcs96::and_immed_3w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = OP1 & reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP3, TMP);
	next(6);
}

void Mcs96::and_indirect_3w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r16(OP1);
	TMP &= reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP3, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(8); // +4 when external
	} else {
		next(7); // +4 when external
	}
}

void Mcs96::and_indexed_3w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r16(OP1);
	TMP &= reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP3, TMP);
	next(m_long_index ? 8 : 7);
}

void Mcs96::add_direct_3w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = reg_r16(OP1);
	TMP = do_add(reg_r16(OP2), TMP);
	reg_w16(OP3, TMP);
	next(5);
}

void Mcs96::add_immed_3w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = do_add(reg_r16(OP2), OP1);
	reg_w16(OP3, TMP);
	next(6);
}

void Mcs96::add_indirect_3w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r16(OP1);
	TMP = do_add(reg_r16(OP2), TMP);
	reg_w16(OP3, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(8); // +4 when external
	} else {
		next(7); // +4 when external
	}
}

void Mcs96::add_indexed_3w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r16(OP1);
	TMP = do_add(reg_r16(OP2), TMP);
	reg_w16(OP3, TMP);
	next(m_long_index ? 8 : 7);
}

void Mcs96::sub_direct_3w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = reg_r16(OP1);
	TMP = do_sub(reg_r16(OP2), TMP);
	reg_w16(OP3, TMP);
	next(5);
}

void Mcs96::sub_immed_3w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = do_sub(reg_r16(OP2), OP1);
	reg_w16(OP3, TMP);
	next(6);
}

void Mcs96::sub_indirect_3w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r16(OP1);
	TMP = do_sub(reg_r16(OP2), TMP);
	reg_w16(OP3, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(8); // +4 when external
	} else {
		next(7); // +4 when external
	}
}

void Mcs96::sub_indexed_3w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r16(OP1);
	TMP = do_sub(reg_r16(OP2), TMP);
	reg_w16(OP3, TMP);
	next(m_long_index ? 8 : 7);
}

void Mcs96::mulu_direct_3w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = reg_r16(OP1);
	TMP *= reg_r16(OP2);
	OP3 &= 0xfc;
	reg_w16(OP3, TMP);
	reg_w16(OP3+2, TMP >> 16);
	next(26);
}

void Mcs96::mulu_immed_3w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = OP1 * reg_r16(OP2);
	OP3 &= 0xfc;
	reg_w16(OP3, TMP);
	reg_w16(OP3+2, TMP >> 16);
	next(27);
}

void Mcs96::mulu_indirect_3w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r16(OP1);
	TMP *= reg_r16(OP2);
	OP3 &= 0xfc;
	reg_w16(OP3, TMP);
	reg_w16(OP3+2, TMP >> 16);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(29); // +4 when external
	} else {
		next(28); // +4 when external
	}
}

void Mcs96::mulu_indexed_3w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r16(OP1);
	TMP *= reg_r16(OP2);
	OP3 &= 0xfc;
	reg_w16(OP3, TMP);
	reg_w16(OP3+2, TMP >> 16);
	next(m_long_index ? 29 : 28);
}

void Mcs96::mul_direct_3w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = reg_r16(OP1);
	TMP = int16_t(reg_r16(OP2)) * int16_t(TMP);
	OP3 &= 0xfc;
	reg_w16(OP3, TMP);
	reg_w16(OP3+2, TMP >> 16);
	next(30);
}

void Mcs96::mul_immed_3w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = int16_t(OP1) * int16_t(reg_r16(OP2));
	OP3 &= 0xfc;
	reg_w16(OP3, TMP);
	reg_w16(OP3+2, TMP >> 16);
	next(31);
}

void Mcs96::mul_indirect_3w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r16(OP1);
	TMP = int16_t(reg_r16(OP2)) * int16_t(TMP);
	OP3 &= 0xfc;
	reg_w16(OP3, TMP);
	reg_w16(OP3+2, TMP >> 16);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(33); // +4 when external
	} else {
		next(32); // +4 when external
	}
}

void Mcs96::mul_indexed_3w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r16(OP1);
	TMP = int16_t(reg_r16(OP2)) * int16_t(TMP);
	OP3 &= 0xfc;
	reg_w16(OP3, TMP);
	reg_w16(OP3+2, TMP >> 16);
	next(m_long_index ? 33 : 32);
}

void Mcs96::andb_direct_3b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = reg_r8(OP1);
	TMP &= reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP3, TMP);
	next(5);
}

void Mcs96::andb_immed_3b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = OP1 & reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP3, TMP);
	next(5);
}

void Mcs96::andb_indirect_3b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r8(OP1);
	TMP &= reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP3, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(8); // +4 when external
	} else {
		next(7); // +4 when external
	}
}

void Mcs96::andb_indexed_3b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r8(OP1);
	TMP &= reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP3, TMP);
	next(m_long_index ? 8 : 7);
}

void Mcs96::addb_direct_3b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = reg_r8(OP1);
	TMP = do_addb(reg_r8(OP2), TMP);
	reg_w8(OP3, TMP);
	next(5);
}

void Mcs96::addb_immed_3b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = do_addb(reg_r8(OP2), OP1);
	reg_w8(OP3, TMP);
	next(5);
}

void Mcs96::addb_indirect_3b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r8(OP1);
	TMP = do_addb(reg_r8(OP2), TMP);
	reg_w8(OP3, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(8); // +4 when external
	} else {
		next(7); // +4 when external
	}
}

void Mcs96::addb_indexed_3b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r8(OP1);
	TMP = do_addb(reg_r8(OP2), TMP);
	reg_w8(OP3, TMP);
	next(m_long_index ? 8 : 7);
}

void Mcs96::subb_direct_3b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = reg_r8(OP1);
	TMP = do_subb(reg_r8(OP2), TMP);
	reg_w8(OP3, TMP);
	next(5);
}

void Mcs96::subb_immed_3b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = do_subb(reg_r8(OP2), OP1);
	reg_w8(OP3, TMP);
	next(5);
}

void Mcs96::subb_indirect_3b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r8(OP1);
	TMP = do_subb(reg_r8(OP2), TMP);
	reg_w8(OP3, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(8); // +4 when external
	} else {
		next(7); // +4 when external
	}
}

void Mcs96::subb_indexed_3b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r8(OP1);
	TMP = do_subb(reg_r8(OP2), TMP);
	reg_w8(OP3, TMP);
	next(m_long_index ? 8 : 7);
}

void Mcs96::mulub_direct_3e_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = reg_r8(OP1);
	TMP *= reg_r8(OP2);
	reg_w16(OP3, TMP);
	next(18);
}

void Mcs96::mulub_immed_3e_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = OP1 * reg_r8(OP2);
	reg_w16(OP3, TMP);
	next(18);
}

void Mcs96::mulub_indirect_3e_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r8(OP1);
	TMP *= reg_r8(OP2);
	reg_w16(OP3, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(21); // +4 when external
	} else {
		next(20); // +4 when external
	}
}

void Mcs96::mulub_indexed_3e_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r8(OP1);
	TMP *= reg_r8(OP2);
	reg_w16(OP3, TMP);
	next(m_long_index ? 21 : 20);
}

void Mcs96::mulb_direct_3e_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = reg_r8(OP1);
	TMP = int8_t(reg_r8(OP2)) * int8_t(TMP);
	reg_w16(OP3, TMP);
	next(22);
}

void Mcs96::mulb_immed_3e_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = int8_t(OP1) * int8_t(reg_r8(OP2));
	reg_w16(OP3, TMP);
	next(22);
}

void Mcs96::mulb_indirect_3e_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r8(OP1);
	TMP = int8_t(reg_r8(OP2)) * int8_t(TMP);
	reg_w16(OP3, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(25); // +4 when external
	} else {
		next(24); // +4 when external
	}
}

void Mcs96::mulb_indexed_3e_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP3 = read_pc();
	TMP = any_r8(OP1);
	TMP = int8_t(reg_r8(OP2)) * int8_t(TMP);
	reg_w16(OP3, TMP);
	next(m_long_index ? 25 : 24);
}

void Mcs96::and_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r16(OP1);
	TMP &= reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP2, TMP);
	next(4);
}

void Mcs96::and_immed_2w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	TMP = OP1 & reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP2, TMP);
	next(5);
}

void Mcs96::and_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r16(OP1);
	TMP &= reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::and_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r16(OP1);
	TMP &= reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP2, TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::add_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r16(OP1);
	TMP = do_add(reg_r16(OP2), TMP);
	reg_w16(OP2, TMP);
	next(4);
}

void Mcs96::add_immed_2w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	TMP = do_add(reg_r16(OP2), OP1);
	reg_w16(OP2, TMP);
	next(5);
}

void Mcs96::add_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r16(OP1);
	TMP = do_add(reg_r16(OP2), TMP);
	reg_w16(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::add_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r16(OP1);
	TMP = do_add(reg_r16(OP2), TMP);
	reg_w16(OP2, TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::sub_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r16(OP1);
	TMP = do_sub(reg_r16(OP2), TMP);
	reg_w16(OP2, TMP);
	next(4);
}

void Mcs96::sub_immed_2w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	TMP = do_sub(reg_r16(OP2), OP1);
	reg_w16(OP2, TMP);
	next(5);
}

void Mcs96::sub_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r16(OP1);
	TMP = do_sub(reg_r16(OP2), TMP);
	reg_w16(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::sub_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r16(OP1);
	TMP = do_sub(reg_r16(OP2), TMP);
	reg_w16(OP2, TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::mulu_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP2 &= 0xfc;
	TMP = reg_r16(OP1);
	TMP *= reg_r16(OP2);
	reg_w16(OP2, TMP);
	reg_w16(OP2+2, TMP >> 16);
	next(25);
}

void Mcs96::mulu_immed_2w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	OP2 &= 0xfc;
	TMP = OP1 * reg_r16(OP2);
	reg_w16(OP2, TMP);
	reg_w16(OP2+2, TMP >> 16);
	next(26);
}

void Mcs96::mulu_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP2 &= 0xfc;
	TMP = any_r16(OP1);
	TMP *= reg_r16(OP2);
	reg_w16(OP2, TMP);
	reg_w16(OP2+2, TMP >> 16);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(28); // +4 when external
	} else {
		next(27); // +4 when external
	}
}

void Mcs96::mulu_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP2 &= 0xfc;
	TMP = any_r16(OP1);
	TMP *= reg_r16(OP2);
	reg_w16(OP2, TMP);
	reg_w16(OP2+2, TMP >> 16);
	next(m_long_index ? 28 : 27);
}

void Mcs96::mul_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP2 &= 0xfc;
	TMP = reg_r16(OP1);
	TMP = int16_t(reg_r16(OP2)) * int16_t(TMP);
	reg_w16(OP2, TMP);
	reg_w16(OP2+2, TMP >> 16);
	next(29);
}

void Mcs96::mul_immed_2w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	OP2 &= 0xfc;
	TMP = int16_t(OP1) * int16_t(reg_r16(OP2));
	reg_w16(OP2, TMP);
	reg_w16(OP2+2, TMP >> 16);
	next(30);
}

void Mcs96::mul_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP2 &= 0xfc;
	TMP = any_r16(OP1);
	TMP = int16_t(reg_r16(OP2)) * int16_t(TMP);
	reg_w16(OP2, TMP);
	reg_w16(OP2+2, TMP >> 16);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(32); // +4 when external
	} else {
		next(31); // +4 when external
	}
}

void Mcs96::mul_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP2 &= 0xfc;
	TMP = any_r16(OP1);
	TMP = int16_t(reg_r16(OP2)) * int16_t(TMP);
	reg_w16(OP2, TMP);
	reg_w16(OP2+2, TMP >> 16);
	next(m_long_index ? 32 : 31);
}

void Mcs96::andb_direct_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r8(OP1);
	TMP &= reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP2, TMP);
	next(4);
}

void Mcs96::andb_immed_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = OP1 & reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP2, TMP);
	next(4);
}

void Mcs96::andb_indirect_2b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r8(OP1);
	TMP &= reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::andb_indexed_2b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r8(OP1);
	TMP &= reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP2, TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::addb_direct_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r8(OP1);
	TMP = do_addb(reg_r8(OP2), TMP);
	reg_w8(OP2, TMP);
	next(4);
}

void Mcs96::addb_immed_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = do_addb(reg_r8(OP2), OP1);
	reg_w8(OP2, TMP);
	next(4);
}

void Mcs96::addb_indirect_2b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r8(OP1);
	TMP = do_addb(reg_r8(OP2), TMP);
	reg_w8(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::addb_indexed_2b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r8(OP1);
	TMP = do_addb(reg_r8(OP2), TMP);
	reg_w8(OP2, TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::subb_direct_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r8(OP1);
	TMP = do_subb(reg_r8(OP2), TMP);
	reg_w8(OP2, TMP);
	next(4);
}

void Mcs96::subb_immed_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = do_subb(reg_r8(OP2), OP1);
	reg_w8(OP2, TMP);
	next(4);
}

void Mcs96::subb_indirect_2b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r8(OP1);
	TMP = do_subb(reg_r8(OP2), TMP);
	reg_w8(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::subb_indexed_2b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r8(OP1);
	TMP = do_subb(reg_r8(OP2), TMP);
	reg_w8(OP2, TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::mulub_direct_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP2 &= 0xfe;
	TMP = reg_r8(OP1);
	TMP *= reg_r8(OP2);
	reg_w16(OP2, TMP);
	next(17);
}

void Mcs96::mulub_immed_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP2 &= 0xfe;
	TMP = OP1 * reg_r8(OP2);
	reg_w16(OP2, TMP);
	next(17);
}

void Mcs96::mulub_indirect_2b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP2 &= 0xfe;
	TMP = any_r8(OP1);
	TMP *= reg_r8(OP2);
	reg_w16(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(20); // +4 when external
	} else {
		next(19); // +4 when external
	}
}

void Mcs96::mulub_indexed_2b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP2 &= 0xfe;
	TMP = any_r8(OP1);
	TMP *= reg_r8(OP2);
	reg_w16(OP2, TMP);
	next(m_long_index ? 20 : 19);
}

void Mcs96::mulb_direct_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP2 &= 0xfe;
	TMP = reg_r8(OP1);
	TMP = int8_t(reg_r16(OP2)) * int8_t(TMP);
	reg_w16(OP2, TMP);
	next(21);
}

void Mcs96::mulb_immed_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP2 &= 0xfe;
	TMP = int8_t(OP1) * int8_t(reg_r8(OP2));
	reg_w16(OP2, TMP);
	next(21);
}

void Mcs96::mulb_indirect_2b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP2 &= 0xfe;
	TMP = any_r8(OP1);
	TMP = int8_t(reg_r8(OP2)) * int8_t(TMP);
	reg_w16(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(24); // +4 when external
	} else {
		next(23); // +4 when external
	}
}

void Mcs96::mulb_indexed_2b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP2 &= 0xfe;
	TMP = any_r8(OP1);
	TMP = int8_t(reg_r8(OP2)) * int8_t(TMP);
	reg_w16(OP2, TMP);
	next(m_long_index ? 24 : 23);
}

void Mcs96::or_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r16(OP1);
	TMP |= reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP2, TMP);
	next(4);
}

void Mcs96::or_immed_2w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	TMP = OP1 | reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP2, TMP);
	next(5);
}

void Mcs96::or_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r16(OP1);
	TMP |= reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::or_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r16(OP1);
	TMP |= reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP2, TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::xor_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r16(OP1);
	TMP ^= reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP2, TMP);
	next(4);
}

void Mcs96::xor_immed_2w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	TMP = OP1 ^ reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP2, TMP);
	next(5);
}

void Mcs96::xor_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r16(OP1);
	TMP ^= reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::xor_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r16(OP1);
	TMP ^= reg_r16(OP2);
	set_nz16(TMP);
	reg_w16(OP2, TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::cmp_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r16(OP1);
	do_sub(reg_r16(OP2), TMP);
	next(4);
}

void Mcs96::cmp_immed_2w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	do_sub(reg_r16(OP2), OP1);
	next(5);
}

void Mcs96::cmp_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r16(OP1);
	do_sub(reg_r16(OP2), TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::cmp_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r16(OP1);
	do_sub(reg_r16(OP2), TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::divu_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP2 &= 0xfc;
	PSW &= ~F_V;
	OP1 = reg_r16(OP1);
	if(OP1) {
		TMP = reg_r16(OP2);
		TMP |= uint32_t(reg_r16(OP2+2)) << 16;
		uint32_t TMP2 = TMP / OP1;
		if(TMP2 > 65535)
			PSW |= F_V|F_VT;
		TMP = TMP % OP1;
		TMP = (TMP2 & 0xffff) | ((TMP & 0xffff) << 16);
		reg_w16(OP2, TMP);
		reg_w16(OP2+2, TMP >> 16);
	} else
		PSW |= F_V|F_VT;
	next(25);
}

void Mcs96::divu_immed_2w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	OP2 &= 0xfc;
	PSW &= ~F_V;
	if(OP1) {
		TMP = reg_r16(OP2);
		TMP |= uint32_t(reg_r16(OP2+2)) << 16;
		uint32_t TMP2 = TMP / OP1;
		if(TMP2 > 65535)
			PSW |= F_V|F_VT;
		TMP = TMP % OP1;
		TMP = (TMP2 & 0xffff) | ((TMP & 0xffff) << 16);
		reg_w16(OP2, TMP);
		reg_w16(OP2+2, TMP >> 16);
	} else
		PSW |= F_V|F_VT;
	next(26);
}

void Mcs96::divu_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP2 &= 0xfc;
	PSW &= ~F_V;
	uint32_t d = any_r16(OP1);
	if(d) {
		TMP = reg_r16(OP2);
		TMP |= uint32_t(reg_r16(OP2+2)) << 16;
		uint32_t TMP2 = TMP / d;
		if(TMP2 > 65535)
			PSW |= F_V|F_VT;
		TMP = TMP % d;
		TMP = (TMP2 & 0xffff) | ((TMP & 0xffff) << 16);
		reg_w16(OP2, TMP);
		reg_w16(OP2+2, TMP >> 16);
	} else
		PSW |= F_V|F_VT;
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(29); // +4 when external
	} else {
		next(28); // +4 when external
	}
}

void Mcs96::divu_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP2 &= 0xfc;
	PSW &= ~F_V;
	uint32_t d = any_r16(OP1);
	if(d) {
		TMP = reg_r16(OP2);
		TMP |= uint32_t(reg_r16(OP2+2)) << 16;
		uint32_t TMP2 = TMP / d;
		if(TMP2 > 65535)
			PSW |= F_V|F_VT;
		TMP = TMP % d;
		TMP = (TMP2 & 0xffff) | ((TMP & 0xffff) << 16);
		reg_w16(OP2, TMP);
		reg_w16(OP2+2, TMP >> 16);
	} else
		PSW |= F_V|F_VT;
	next(m_long_index ? 29 : 28);
}

void Mcs96::div_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	OP2 &= 0xfc;
	PSW &= ~F_V;
	OP1 = reg_r16(OP1);
	if(OP1) {
		TMP = reg_r16(OP2);
		TMP |= uint32_t(reg_r16(OP2+2)) << 16;
		int64_t TMP2 = int64_t(int32_t(TMP)) / int16_t(OP1);
		if(TMP2 > 32767 || TMP2 < -32768)
			PSW |= F_V|F_VT;
		TMP = int64_t(int32_t(TMP)) % int16_t(OP1);
		TMP = (TMP2 & 0xffff) | ((TMP & 0xffff) << 16);
		reg_w16(OP2, TMP);
		reg_w16(OP2+2, TMP >> 16);
	} else
		PSW |= F_V|F_VT;
	next(30);
}

void Mcs96::div_immed_2w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	OP2 &= 0xfc;
	PSW &= ~F_V;
	if(OP1) {
		TMP = reg_r16(OP2);
		TMP |= uint32_t(reg_r16(OP2+2)) << 16;
		int64_t TMP2 = int64_t(int32_t(TMP)) / int16_t(OP1);
		if(TMP2 > 32767 || TMP2 < -32768)
			PSW |= F_V|F_VT;
		TMP = int64_t(int32_t(TMP)) % int16_t(OP1);
		TMP = (TMP2 & 0xffff) | ((TMP & 0xffff) << 16);
		reg_w16(OP2, TMP);
		reg_w16(OP2+2, TMP >> 16);
	} else
		PSW |= F_V|F_VT;
	next(30);
}

void Mcs96::div_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	OP2 &= 0xfc;
	PSW &= ~F_V;
	int32_t d = int16_t(any_r16(OP1));
	if(d) {
		TMP = reg_r16(OP2);
		TMP |= uint32_t(reg_r16(OP2+2)) << 16;
		int64_t TMP2 = int64_t(int32_t(TMP)) / d;
		if(TMP2 > 32767 || TMP2 < -32768)
			PSW |= F_V|F_VT;
		TMP = int64_t(int32_t(TMP)) % d;
		TMP = (TMP2 & 0xffff) | ((TMP & 0xffff) << 16);
		reg_w16(OP2, TMP);
		reg_w16(OP2+2, TMP >> 16);
	} else
		PSW |= F_V|F_VT;
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(33); // +4 when external
	} else {
		next(32); // +4 when external
	}
}

void Mcs96::div_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	OP2 &= 0xfc;
	PSW &= ~F_V;
	int32_t d = int16_t(any_r16(OP1));
	if(d) {
		TMP = reg_r16(OP2);
		TMP |= uint32_t(reg_r16(OP2+2)) << 16;
		int64_t TMP2 = int64_t(int32_t(TMP)) / d;
		if(TMP2 > 32767 || TMP2 < -32768)
			PSW |= F_V|F_VT;
		TMP = int64_t(int32_t(TMP)) % d;
		TMP = (TMP2 & 0xffff) | ((TMP & 0xffff) << 16);
		reg_w16(OP2, TMP);
		reg_w16(OP2+2, TMP >> 16);
	} else
		PSW |= F_V|F_VT;
	next(m_long_index ? 33 : 32);
}

void Mcs96::orb_direct_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r8(OP1);
	TMP |= reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP2, TMP);
	next(4);
}

void Mcs96::orb_immed_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = OP1 | reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP2, TMP);
	next(4);
}

void Mcs96::orb_indirect_2b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r8(OP1);
	TMP |= reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::orb_indexed_2b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r8(OP1);
	TMP |= reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP2, TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::xorb_direct_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r8(OP1);
	TMP ^= reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP2, TMP);
	next(4);
}

void Mcs96::xorb_immed_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = OP1 ^ reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP2, TMP);
	next(4);
}

void Mcs96::xorb_indirect_2b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r8(OP1);
	TMP ^= reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::xorb_indexed_2b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r8(OP1);
	TMP ^= reg_r8(OP2);
	set_nz8(TMP);
	reg_w8(OP2, TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::cmpb_direct_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r8(OP1);
	do_subb(reg_r8(OP2), TMP);
	next(4);
}

void Mcs96::cmpb_immed_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	do_subb(reg_r8(OP2), OP1);
	next(4);
}

void Mcs96::cmpb_indirect_2b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r8(OP1);
	do_subb(reg_r8(OP2), TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::cmpb_indexed_2b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r8(OP1);
	do_subb(reg_r8(OP2), TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::divub_direct_2e_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	PSW &= ~F_V;
	OP1 = reg_r8(OP1);
	if(OP1) {
		TMP = reg_r16(OP2);
		uint32_t TMP2 = TMP / OP1;
		if(TMP2 > 255)
			PSW |= F_V|F_VT;
		TMP = TMP % OP1;
		TMP = (TMP2 & 0xff) | ((TMP & 0xff) << 8);
		reg_w16(OP2, TMP);
	} else
		PSW |= F_V|F_VT;
	next(17);
}

void Mcs96::divub_immed_2e_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	PSW &= ~F_V;
	if(OP1) {
		TMP = reg_r16(OP2);
		uint32_t TMP2 = TMP / OP1;
		if(TMP2 > 255)
			PSW |= F_V|F_VT;
		TMP = TMP % OP1;
		TMP = (TMP2 & 0xff) | ((TMP & 0xff) << 8);
		reg_w16(OP2, TMP);
	} else
		PSW |= F_V|F_VT;
	next(17);
}

void Mcs96::divub_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	PSW &= ~F_V;
	uint32_t d = any_r8(OP1);
	if(d) {
		TMP = reg_r16(OP2);
		uint32_t TMP2 = TMP / d;
		if(TMP2 > 255)
			PSW |= F_V|F_VT;
		TMP = TMP % d;
		TMP = (TMP2 & 0xff) | ((TMP & 0xff) << 8);
		reg_w16(OP2, TMP);
	} else
		PSW |= F_V|F_VT;
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(21); // +4 when external
	} else {
		next(20); // +4 when external
	}
}

void Mcs96::divub_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	PSW &= ~F_V;
	uint32_t d = any_r8(OP1);
	if(d) {
		TMP = reg_r16(OP2);
		uint32_t TMP2 = TMP / d;
		if(TMP2 > 255)
			PSW |= F_V|F_VT;
		TMP = TMP % d;
		TMP = (TMP2 & 0xff) | ((TMP & 0xff) << 8);
		reg_w16(OP2, TMP);
	} else
		PSW |= F_V|F_VT;
	next(m_long_index ? 21 : 20);
}

void Mcs96::divb_direct_2e_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	PSW &= ~F_V;
	OP1 = reg_r8(OP1);
	if(OP1) {
		TMP = reg_r16(OP2);
		uint32_t TMP2 = int16_t(TMP) / int8_t(OP1);
		if(int16_t(TMP2) > 127 || int16_t(TMP2) < -128)
			PSW |= F_V|F_VT;
		TMP = int16_t(TMP) % int8_t(OP1);
		TMP = (TMP2 & 0xff) | ((TMP & 0xff) << 8);
		reg_w16(OP2, TMP);
	} else
		PSW |= F_V|F_VT;
	next(21);
}

void Mcs96::divb_immed_2e_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	PSW &= ~F_V;
	if(OP1) {
		TMP = reg_r16(OP2);
		uint32_t TMP2 = int16_t(TMP) / int8_t(OP1);
		if(int16_t(TMP2) > 127 || int16_t(TMP2) < -128)
			PSW |= F_V|F_VT;
		TMP = int16_t(TMP) % int8_t(OP1);
		TMP = (TMP2 & 0xff) | ((TMP & 0xff) << 8);
		reg_w16(OP2, TMP);
	} else
		PSW |= F_V|F_VT;
	next(21);
}

void Mcs96::divb_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	PSW &= ~F_V;
	int32_t d = int8_t(any_r8(OP1));
	if(d) {
		TMP = reg_r16(OP2);
		uint32_t TMP2 = int16_t(TMP) / d;
		if(int16_t(TMP2) > 127 || int16_t(TMP2) < -128)
			PSW |= F_V|F_VT;
		TMP = int16_t(TMP) % d;
		TMP = (TMP2 & 0xff) | ((TMP & 0xff) << 8);
		reg_w16(OP2, TMP);
	} else
		PSW |= F_V|F_VT;
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(25); // +4 when external
	} else {
		next(24); // +4 when external
	}
}

void Mcs96::divb_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	PSW &= ~F_V;
	int32_t d = int8_t(any_r8(OP1));
	if(d) {
		TMP = reg_r16(OP2);
		uint32_t TMP2 = int16_t(TMP) / d;
		if(int16_t(TMP2) > 127 || int16_t(TMP2) < -128)
			PSW |= F_V|F_VT;
		TMP = int16_t(TMP) % d;
		TMP = (TMP2 & 0xff) | ((TMP & 0xff) << 8);
		reg_w16(OP2, TMP);
	} else
		PSW |= F_V|F_VT;
	next(m_long_index ? 25 : 24);
}

void Mcs96::ld_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	reg_w16(OP2, reg_r16(OP1));
	next(4);
}

void Mcs96::ld_immed_2w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	reg_w16(OP2, OP1);
	next(5);
}

void Mcs96::ld_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	reg_w16(OP2, any_r16(OP1));
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::ld_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	reg_w16(OP2, any_r16(OP1));
	next(m_long_index ? 7 : 6);
}

void Mcs96::addc_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r16(OP1);
	TMP = do_addc(reg_r16(OP2), TMP);
	reg_w16(OP2, TMP);
	next(4);
}

void Mcs96::addc_immed_2w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	TMP = do_addc(reg_r16(OP2), OP1);
	reg_w16(OP2, TMP);
	next(5);
}

void Mcs96::addc_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r16(OP1);
	TMP = do_addc(reg_r16(OP2), TMP);
	reg_w16(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::addc_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r16(OP1);
	TMP = do_addc(reg_r16(OP2), TMP);
	reg_w16(OP2, TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::subc_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r16(OP1);
	TMP = do_subc(reg_r16(OP2), TMP);
	reg_w16(OP2, TMP);
	next(4);
}

void Mcs96::subc_immed_2w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	OP2 = read_pc();
	TMP = do_subc(reg_r16(OP2), OP1);
	reg_w16(OP2, TMP);
	next(5);
}

void Mcs96::subc_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r16(OP1);
	TMP = do_subc(reg_r16(OP2), TMP);
	reg_w16(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::subc_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r16(OP1);
	TMP = do_subc(reg_r16(OP2), TMP);
	reg_w16(OP2, TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::ldbze_direct_2e_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	reg_w16(OP2, uint8_t(reg_r8(OP1)));
	next(4);
}

void Mcs96::ldbze_immed_2e_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	reg_w16(OP2, uint8_t(OP1));
	next(4);
}

void Mcs96::ldbze_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	reg_w16(OP2, uint8_t(any_r8(OP1)));
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::ldbze_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	reg_w16(OP2, uint8_t(any_r8(OP1)));
	next(m_long_index ? 7 : 6);
}

void Mcs96::ldb_direct_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	reg_w8(OP2, reg_r8(OP1));
	next(4);
}

void Mcs96::ldb_immed_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	reg_w8(OP2, OP1);
	next(4);
}

void Mcs96::ldb_indirect_2b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	reg_w8(OP2, any_r8(OP1));
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::ldb_indexed_2b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	reg_w8(OP2, any_r8(OP1));
	next(m_long_index ? 7 : 6);
}

void Mcs96::addcb_direct_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r8(OP1);
	TMP = do_addcb(reg_r8(OP2), TMP);
	reg_w8(OP2, TMP);
	next(4);
}

void Mcs96::addcb_immed_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = do_addcb(reg_r8(OP2), OP1);
	reg_w8(OP2, TMP);
	next(4);
}

void Mcs96::addcb_indirect_2b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r8(OP1);
	TMP = do_addcb(reg_r8(OP2), TMP);
	reg_w8(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::addcb_indexed_2b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r8(OP1);
	TMP = do_addcb(reg_r8(OP2), TMP);
	reg_w8(OP2, TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::subcb_direct_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = reg_r8(OP1);
	TMP = do_subcb(reg_r8(OP2), TMP);
	reg_w8(OP2, TMP);
	next(4);
}

void Mcs96::subcb_immed_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	TMP = do_subcb(reg_r8(OP2), OP1);
	reg_w8(OP2, TMP);
	next(4);
}

void Mcs96::subcb_indirect_2b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	TMP = any_r8(OP1);
	TMP = do_subcb(reg_r8(OP2), TMP);
	reg_w8(OP2, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::subcb_indexed_2b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	TMP = any_r8(OP1);
	TMP = do_subcb(reg_r8(OP2), TMP);
	reg_w8(OP2, TMP);
	next(m_long_index ? 7 : 6);
}

void Mcs96::ldbse_direct_2e_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	reg_w16(OP2, int8_t(reg_r8(OP1)));
	next(4);
}

void Mcs96::ldbse_immed_2e_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	reg_w16(OP2, int8_t(OP1));
	next(4);
}

void Mcs96::ldbse_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	reg_w16(OP2, int8_t(any_r8(OP1)));
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(7); // +4 when external
	} else {
		next(6); // +4 when external
	}
}

void Mcs96::ldbse_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	reg_w16(OP2, int8_t(any_r8(OP1)));
	next(m_long_index ? 7 : 6);
}

void Mcs96::st_direct_2w_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	reg_w16(OP1, reg_r16(OP2));
	next(4);
}

void Mcs96::st_indirect_2w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	any_w16(OP1, reg_r16(OP2));
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(8); // +4 when external
	} else {
		next(7); // +4 when external
	}
}

void Mcs96::st_indexed_2w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	any_w16(OP1, reg_r16(OP2));
	next(m_long_index ? 8 : 7);
}

void Mcs96::stb_direct_2b_full()
{
	OP1 = read_pc();
	OP2 = read_pc();
	reg_w8(OP1, reg_r8(OP2));
	next(4);
}

void Mcs96::stb_indirect_2b_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	OP2 = read_pc();
	any_w8(OP1, reg_r8(OP2));
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 1);
		next(8); // +4 when external
	} else {
		next(7); // +4 when external
	}
}

void Mcs96::stb_indexed_2b_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else if(OP1 & 0x80)
		OP1 |= 0xff00;
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	OP2 = read_pc();
	any_w8(OP1, reg_r8(OP2));
	next(m_long_index ? 8 : 7);
}

void Mcs96::push_direct_1w_full()
{
	OP1 = read_pc();
	TMP = reg_r16(0x18);
	TMP -= 2;
	reg_w16(0x18, TMP);
	OP1 = reg_r16(OP1);
	any_w16(TMP, OP1);
	next(8); // +4 is external sp
}

void Mcs96::push_immed_1w_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	TMP = reg_r16(0x18);
	TMP -= 2;
	reg_w16(0x18, TMP);
	any_w16(TMP, OP1);
	next(8); // +4 is external sp
}

void Mcs96::push_indirect_1w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	TMP = reg_r16(0x18);
	TMP -= 2;
	reg_w16(0x18, TMP);
	OP1 = any_r16(OP1);
	any_w16(TMP, OP1);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(12); // +4 when external
	} else {
		next(11); // +4 when external
	}
}

void Mcs96::push_indexed_1w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else
		OP1 = int8_t(OP1);
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	TMP = reg_r16(0x18);
	TMP -= 2;
	reg_w16(0x18, TMP);
	OP1 = any_r16(OP1);
	any_w16(TMP, OP1);
	next(m_long_index ? 12 : 11);
}

void Mcs96::pop_direct_1w_full()
{
	OP1 = read_pc();
	TMP = reg_r16(0x18);
	reg_w16(0x18, TMP+2);
	TMP = any_r16(TMP);
	reg_w16(OP1, TMP);
	next(12); // +2 when external sp
}

void Mcs96::pop_indirect_1w_full()
{
	OPI = read_pc();
	OP1 = reg_r16(OPI);
	TMP = reg_r16(0x18);
	reg_w16(0x18, TMP+2);
	TMP = any_r16(TMP);
	if((OPI & 0xfe) == 0x18)
		OP1 += 2;
	any_w16(OP1, TMP);
	if(OPI & 0x01) {
		reg_w16(OPI, OP1 + 2);
		next(14); // +4 when external
	} else {
		next(14); // +4 when external
	}
}

void Mcs96::pop_indexed_1w_full()
{
	OPI = read_pc();
	OP1 = read_pc();
	if(OPI & 0x01) {
		m_long_index = true;
		OPI &= 0xfe;
		OP1 |= read_pc() << 8;
	} else
		OP1 = int8_t(OP1);
	if(OPI) {
		OP1 += reg_r16(OPI);
	}
	TMP = reg_r16(0x18);
	reg_w16(0x18, TMP+2);
	TMP = any_r16(TMP);
	any_w16(OP1, TMP);
	next(m_long_index ? 14 : 14);
}

void Mcs96::jnst_rel8_full()
{
	OP1 = int8_t(read_pc());
	if(!(PSW & F_ST)) {
		PC += OP1;
		next(8);
	} else {
		PSW &= ~F_VT;
		next(4);
	}
}

void Mcs96::jnh_rel8_full()
{
	OP1 = int8_t(read_pc());
	if((PSW & (F_C|F_Z)) != F_C) {
		PC += OP1;
		next(8);
	} else {
		next(4);
	}
}

void Mcs96::jgt_rel8_full()
{
	OP1 = int8_t(read_pc());
	if(!(PSW & (F_Z|F_N))) {
		PC += OP1;
		next(8);
	} else {
		next(4);
	}
}

void Mcs96::jnc_rel8_full()
{
	OP1 = int8_t(read_pc());
	if(!(PSW & F_C)) {
		PC += OP1;
		next(8);
	} else {
		next(4);
	}
}

void Mcs96::jnvt_rel8_full()
{
	OP1 = int8_t(read_pc());
	if(!(PSW & F_VT)) {
		PC += OP1;
		next(8);
	} else {
		PSW &= ~F_VT;
		next(4);
	}
}

void Mcs96::jnv_rel8_full()
{
	OP1 = int8_t(read_pc());
	if(!(PSW & F_V)) {
		PC += OP1;
		next(8);
	} else {
		next(4);
	}
}

void Mcs96::jge_rel8_full()
{
	OP1 = int8_t(read_pc());
	if(!(PSW & F_N)) {
		PC += OP1;
		next(8);
	} else {
		next(4);
	}
}

void Mcs96::jne_rel8_full()
{
	OP1 = int8_t(read_pc());
	if(!(PSW & F_Z)) {
		PC += OP1;
		next(8);
	} else {
		next(4);
	}
}

void Mcs96::jst_rel8_full()
{
	OP1 = int8_t(read_pc());
	if(PSW & F_ST) {
		PC += OP1;
		next(8);
	} else {
		PSW &= ~F_VT;
		next(4);
	}
}

void Mcs96::jh_rel8_full()
{
	OP1 = int8_t(read_pc());
	if((PSW & (F_C|F_Z)) == F_C) {
		PC += OP1;
		next(8);
	} else {
		next(4);
	}
}

void Mcs96::jle_rel8_full()
{
	OP1 = int8_t(read_pc());
	if(PSW & (F_Z|F_N)) {
		PC += OP1;
		next(8);
	} else {
		next(4);
	}
}

void Mcs96::jc_rel8_full()
{
	OP1 = int8_t(read_pc());
	if(PSW & F_C) {
		PC += OP1;
		next(8);
	} else {
		next(4);
	}
}

void Mcs96::jvt_rel8_full()
{
	OP1 = int8_t(read_pc());
	if(PSW & F_VT) {
		PSW &= ~F_VT;
		PC += OP1;
		next(8);
	} else {
		next(4);
	}
}

void Mcs96::jv_rel8_full()
{
	OP1 = int8_t(read_pc());
	if(PSW & F_V) {
		PC += OP1;
		next(8);
	} else {
		next(4);
	}
}

void Mcs96::jlt_rel8_full()
{
	OP1 = int8_t(read_pc());
	if(PSW & F_N) {
		PC += OP1;
		next(8);
	} else {
		next(4);
	}
}

void Mcs96::je_rel8_full()
{
	OP1 = int8_t(read_pc());
	if(PSW & F_Z) {
		PC += OP1;
		next(8);
	} else {
		next(4);
	}
}

void Mcs96::djnz_rrel8_full()
{
	OP2 = read_pc();
	OP1 = int8_t(read_pc());
	TMP = reg_r8(OP2);
	TMP = uint8_t(TMP-1);
	reg_w8(OP2, TMP);
	if(TMP) {
		PC += OP1;
		next(9);
	} else {
		next(5);
	}
}

void Mcs96::br_indirect_1n_full()
{
	OPI = read_pc() & 0xfe;
	OP1 = reg_r16(OPI);
	PC = OP1;
	next(8);
}

void Mcs96::ljmp_rel16_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	PC += OP1;
	next(8);
}

void Mcs96::lcall_rel16_full()
{
	OP1 = read_pc();
	OP1 |= read_pc() << 8;
	TMP = reg_r16(0x18);
	TMP -= 2;
	reg_w16(0x18, TMP);
	any_w16(TMP, PC);
	PC += OP1;
	next(13); // +3 for external sp
}

void Mcs96::ret_none_full()
{
	TMP = reg_r16(0x18);
	reg_w16(0x18, TMP+2);
	PC = any_r16(TMP);
	next(12); // +4 for external sp
}

void Mcs96::pushf_none_full()
{
	TMP = reg_r16(0x18);
	TMP -= 2;
	reg_w16(0x18, TMP);
	any_w16(TMP, PSW);
	PSW = 0x0000;
	check_irq();
	next_noirq(8); // +4 for external sp
}

void Mcs96::popf_none_full()
{
	TMP = reg_r16(0x18);
	reg_w16(0x18, TMP+2);
	PSW = any_r16(TMP);
	check_irq();
	next_noirq(9); // +4 for external sp
}

void Mcs96::trap_none_full()
{
	TMP = reg_r16(0x18);
	TMP -= 2;
	reg_w16(0x18, TMP);
	any_w16(TMP, PC);
	PC  = any_r16(0x2010);
	next_noirq(21); // +3 for external sp
}

void Mcs96::clrc_none_full()
{
	PSW &= ~F_C;
	next(4);
}

void Mcs96::setc_none_full()
{
	PSW |= F_C;
	next(4);
}

void Mcs96::di_none_full()
{
	PSW &= ~F_I;
	check_irq();
	next_noirq(4);
}

void Mcs96::ei_none_full()
{
	PSW |= F_I;
	check_irq();
	next_noirq(4);
}

void Mcs96::clrvt_none_full()
{
	PSW &= ~F_VT;
	next(4);
}

void Mcs96::nop_none_full()
{
	next(4);
}

void Mcs96::rst_none_full()
{
	PC = 0x2080;
	next(4);
}

void Mcs96::fetch_full()
{
	m_long_index = false;
	if(irq_requested) {
		int level;
		for(level = 7; level >= 0 && !(PSW & pending_irq & (1<<level)); level--);
		pending_irq &= ~(1<<level);
		OP1 = level;
			TMP = reg_r16(0x18);
		TMP -= 2;
		reg_w16(0x18, TMP);
		any_w16(TMP, PC);
		PC = any_r16(0x2000+2*OP1);
		check_irq();
	}
	PPC = PC;
	OP1 = read_pc();
	if(OP1 == 0xfe) {
		OP1 = read_pc();
		inst_state = 0x100 | OP1;
	} else
		inst_state = OP1;
}

void Mcs96::fetch_noirq_full()
{
	m_long_index = false;
	PPC = PC;
	OP1 = read_pc();
	if(OP1 == 0xfe) {
		OP1 = read_pc();
		inst_state = 0x100 | OP1;
	} else
		inst_state = OP1;
}

void Mcs96::do_exec_full()
{
	switch(inst_state) {
	case 0x000: skip_immed_1b_full(); break;
	case 0x001: clr_direct_1w_full(); break;
	case 0x002: not_direct_1w_full(); break;
	case 0x003: neg_direct_1w_full(); break;
	case 0x004: xch_direct_2w_full(); break;
	case 0x005: dec_direct_1w_full(); break;
	case 0x006: ext_direct_1w_full(); break;
	case 0x007: inc_direct_1w_full(); break;
	case 0x008: shr_immed_or_reg_2w_full(); break;
	case 0x009: shl_immed_or_reg_2w_full(); break;
	case 0x00a: shra_immed_or_reg_2w_full(); break;
	case 0x00c: shrl_immed_or_reg_2w_full(); break;
	case 0x00d: shll_immed_or_reg_2w_full(); break;
	case 0x00e: shral_immed_or_reg_2w_full(); break;
	case 0x00f: norml_direct_2e_full(); break;
	case 0x011: clrb_direct_1b_full(); break;
	case 0x012: notb_direct_1b_full(); break;
	case 0x013: negb_direct_1b_full(); break;
	case 0x014: xchb_direct_2b_full(); break;
	case 0x015: decb_direct_1b_full(); break;
	case 0x016: extb_direct_1b_full(); break;
	case 0x017: incb_direct_1b_full(); break;
	case 0x018: shrb_immed_or_reg_2b_full(); break;
	case 0x019: shlb_immed_or_reg_2b_full(); break;
	case 0x01a: shrab_immed_or_reg_2b_full(); break;
	case 0x020: sjmp_rel11_full(); break;
	case 0x021: sjmp_rel11_full(); break;
	case 0x022: sjmp_rel11_full(); break;
	case 0x023: sjmp_rel11_full(); break;
	case 0x024: sjmp_rel11_full(); break;
	case 0x025: sjmp_rel11_full(); break;
	case 0x026: sjmp_rel11_full(); break;
	case 0x027: sjmp_rel11_full(); break;
	case 0x028: scall_rel11_full(); break;
	case 0x029: scall_rel11_full(); break;
	case 0x02a: scall_rel11_full(); break;
	case 0x02b: scall_rel11_full(); break;
	case 0x02c: scall_rel11_full(); break;
	case 0x02d: scall_rel11_full(); break;
	case 0x02e: scall_rel11_full(); break;
	case 0x02f: scall_rel11_full(); break;
	case 0x030: jbc_brrel8_full(); break;
	case 0x031: jbc_brrel8_full(); break;
	case 0x032: jbc_brrel8_full(); break;
	case 0x033: jbc_brrel8_full(); break;
	case 0x034: jbc_brrel8_full(); break;
	case 0x035: jbc_brrel8_full(); break;
	case 0x036: jbc_brrel8_full(); break;
	case 0x037: jbc_brrel8_full(); break;
	case 0x038: jbs_brrel8_full(); break;
	case 0x039: jbs_brrel8_full(); break;
	case 0x03a: jbs_brrel8_full(); break;
	case 0x03b: jbs_brrel8_full(); break;
	case 0x03c: jbs_brrel8_full(); break;
	case 0x03d: jbs_brrel8_full(); break;
	case 0x03e: jbs_brrel8_full(); break;
	case 0x03f: jbs_brrel8_full(); break;
	case 0x040: and_direct_3w_full(); break;
	case 0x041: and_immed_3w_full(); break;
	case 0x042: and_indirect_3w_full(); break;
	case 0x043: and_indexed_3w_full(); break;
	case 0x044: add_direct_3w_full(); break;
	case 0x045: add_immed_3w_full(); break;
	case 0x046: add_indirect_3w_full(); break;
	case 0x047: add_indexed_3w_full(); break;
	case 0x048: sub_direct_3w_full(); break;
	case 0x049: sub_immed_3w_full(); break;
	case 0x04a: sub_indirect_3w_full(); break;
	case 0x04b: sub_indexed_3w_full(); break;
	case 0x04c: mulu_direct_3w_full(); break;
	case 0x04d: mulu_immed_3w_full(); break;
	case 0x04e: mulu_indirect_3w_full(); break;
	case 0x04f: mulu_indexed_3w_full(); break;
	case 0x050: andb_direct_3b_full(); break;
	case 0x051: andb_immed_3b_full(); break;
	case 0x052: andb_indirect_3b_full(); break;
	case 0x053: andb_indexed_3b_full(); break;
	case 0x054: addb_direct_3b_full(); break;
	case 0x055: addb_immed_3b_full(); break;
	case 0x056: addb_indirect_3b_full(); break;
	case 0x057: addb_indexed_3b_full(); break;
	case 0x058: subb_direct_3b_full(); break;
	case 0x059: subb_immed_3b_full(); break;
	case 0x05a: subb_indirect_3b_full(); break;
	case 0x05b: subb_indexed_3b_full(); break;
	case 0x05c: mulub_direct_3e_full(); break;
	case 0x05d: mulub_immed_3e_full(); break;
	case 0x05e: mulub_indirect_3e_full(); break;
	case 0x05f: mulub_indexed_3e_full(); break;
	case 0x060: and_direct_2w_full(); break;
	case 0x061: and_immed_2w_full(); break;
	case 0x062: and_indirect_2w_full(); break;
	case 0x063: and_indexed_2w_full(); break;
	case 0x064: add_direct_2w_full(); break;
	case 0x065: add_immed_2w_full(); break;
	case 0x066: add_indirect_2w_full(); break;
	case 0x067: add_indexed_2w_full(); break;
	case 0x068: sub_direct_2w_full(); break;
	case 0x069: sub_immed_2w_full(); break;
	case 0x06a: sub_indirect_2w_full(); break;
	case 0x06b: sub_indexed_2w_full(); break;
	case 0x06c: mulu_direct_2w_full(); break;
	case 0x06d: mulu_immed_2w_full(); break;
	case 0x06e: mulu_indirect_2w_full(); break;
	case 0x06f: mulu_indexed_2w_full(); break;
	case 0x070: andb_direct_2b_full(); break;
	case 0x071: andb_immed_2b_full(); break;
	case 0x072: andb_indirect_2b_full(); break;
	case 0x073: andb_indexed_2b_full(); break;
	case 0x074: addb_direct_2b_full(); break;
	case 0x075: addb_immed_2b_full(); break;
	case 0x076: addb_indirect_2b_full(); break;
	case 0x077: addb_indexed_2b_full(); break;
	case 0x078: subb_direct_2b_full(); break;
	case 0x079: subb_immed_2b_full(); break;
	case 0x07a: subb_indirect_2b_full(); break;
	case 0x07b: subb_indexed_2b_full(); break;
	case 0x07c: mulub_direct_2b_full(); break;
	case 0x07d: mulub_immed_2b_full(); break;
	case 0x07e: mulub_indirect_2b_full(); break;
	case 0x07f: mulub_indexed_2b_full(); break;
	case 0x080: or_direct_2w_full(); break;
	case 0x081: or_immed_2w_full(); break;
	case 0x082: or_indirect_2w_full(); break;
	case 0x083: or_indexed_2w_full(); break;
	case 0x084: xor_direct_2w_full(); break;
	case 0x085: xor_immed_2w_full(); break;
	case 0x086: xor_indirect_2w_full(); break;
	case 0x087: xor_indexed_2w_full(); break;
	case 0x088: cmp_direct_2w_full(); break;
	case 0x089: cmp_immed_2w_full(); break;
	case 0x08a: cmp_indirect_2w_full(); break;
	case 0x08b: cmp_indexed_2w_full(); break;
	case 0x08c: divu_direct_2w_full(); break;
	case 0x08d: divu_immed_2w_full(); break;
	case 0x08e: divu_indirect_2w_full(); break;
	case 0x08f: divu_indexed_2w_full(); break;
	case 0x090: orb_direct_2b_full(); break;
	case 0x091: orb_immed_2b_full(); break;
	case 0x092: orb_indirect_2b_full(); break;
	case 0x093: orb_indexed_2b_full(); break;
	case 0x094: xorb_direct_2b_full(); break;
	case 0x095: xorb_immed_2b_full(); break;
	case 0x096: xorb_indirect_2b_full(); break;
	case 0x097: xorb_indexed_2b_full(); break;
	case 0x098: cmpb_direct_2b_full(); break;
	case 0x099: cmpb_immed_2b_full(); break;
	case 0x09a: cmpb_indirect_2b_full(); break;
	case 0x09b: cmpb_indexed_2b_full(); break;
	case 0x09c: divub_direct_2e_full(); break;
	case 0x09d: divub_immed_2e_full(); break;
	case 0x09e: divub_indirect_2w_full(); break;
	case 0x09f: divub_indexed_2w_full(); break;
	case 0x0a0: ld_direct_2w_full(); break;
	case 0x0a1: ld_immed_2w_full(); break;
	case 0x0a2: ld_indirect_2w_full(); break;
	case 0x0a3: ld_indexed_2w_full(); break;
	case 0x0a4: addc_direct_2w_full(); break;
	case 0x0a5: addc_immed_2w_full(); break;
	case 0x0a6: addc_indirect_2w_full(); break;
	case 0x0a7: addc_indexed_2w_full(); break;
	case 0x0a8: subc_direct_2w_full(); break;
	case 0x0a9: subc_immed_2w_full(); break;
	case 0x0aa: subc_indirect_2w_full(); break;
	case 0x0ab: subc_indexed_2w_full(); break;
	case 0x0ac: ldbze_direct_2e_full(); break;
	case 0x0ad: ldbze_immed_2e_full(); break;
	case 0x0ae: ldbze_indirect_2w_full(); break;
	case 0x0af: ldbze_indexed_2w_full(); break;
	case 0x0b0: ldb_direct_2b_full(); break;
	case 0x0b1: ldb_immed_2b_full(); break;
	case 0x0b2: ldb_indirect_2b_full(); break;
	case 0x0b3: ldb_indexed_2b_full(); break;
	case 0x0b4: addcb_direct_2b_full(); break;
	case 0x0b5: addcb_immed_2b_full(); break;
	case 0x0b6: addcb_indirect_2b_full(); break;
	case 0x0b7: addcb_indexed_2b_full(); break;
	case 0x0b8: subcb_direct_2b_full(); break;
	case 0x0b9: subcb_immed_2b_full(); break;
	case 0x0ba: subcb_indirect_2b_full(); break;
	case 0x0bb: subcb_indexed_2b_full(); break;
	case 0x0bc: ldbse_direct_2e_full(); break;
	case 0x0bd: ldbse_immed_2e_full(); break;
	case 0x0be: ldbse_indirect_2w_full(); break;
	case 0x0bf: ldbse_indexed_2w_full(); break;
	case 0x0c0: st_direct_2w_full(); break;
	case 0x0c2: st_indirect_2w_full(); break;
	case 0x0c3: st_indexed_2w_full(); break;
	case 0x0c4: stb_direct_2b_full(); break;
	case 0x0c6: stb_indirect_2b_full(); break;
	case 0x0c7: stb_indexed_2b_full(); break;
	case 0x0c8: push_direct_1w_full(); break;
	case 0x0c9: push_immed_1w_full(); break;
	case 0x0ca: push_indirect_1w_full(); break;
	case 0x0cb: push_indexed_1w_full(); break;
	case 0x0cc: pop_direct_1w_full(); break;
	case 0x0ce: pop_indirect_1w_full(); break;
	case 0x0cf: pop_indexed_1w_full(); break;
	case 0x0d0: jnst_rel8_full(); break;
	case 0x0d1: jnh_rel8_full(); break;
	case 0x0d2: jgt_rel8_full(); break;
	case 0x0d3: jnc_rel8_full(); break;
	case 0x0d4: jnvt_rel8_full(); break;
	case 0x0d5: jnv_rel8_full(); break;
	case 0x0d6: jge_rel8_full(); break;
	case 0x0d7: jne_rel8_full(); break;
	case 0x0d8: jst_rel8_full(); break;
	case 0x0d9: jh_rel8_full(); break;
	case 0x0da: jle_rel8_full(); break;
	case 0x0db: jc_rel8_full(); break;
	case 0x0dc: jvt_rel8_full(); break;
	case 0x0dd: jv_rel8_full(); break;
	case 0x0de: jlt_rel8_full(); break;
	case 0x0df: je_rel8_full(); break;
	case 0x0e0: djnz_rrel8_full(); break;
	case 0x0e3: br_indirect_1n_full(); break;
	case 0x0e7: ljmp_rel16_full(); break;
	case 0x0ef: lcall_rel16_full(); break;
	case 0x0f0: ret_none_full(); break;
	case 0x0f2: pushf_none_full(); break;
	case 0x0f3: popf_none_full(); break;
	case 0x0f7: trap_none_full(); break;
	case 0x0f8: clrc_none_full(); break;
	case 0x0f9: setc_none_full(); break;
	case 0x0fa: di_none_full(); break;
	case 0x0fb: ei_none_full(); break;
	case 0x0fc: clrvt_none_full(); break;
	case 0x0fd: nop_none_full(); break;
	case 0x0ff: rst_none_full(); break;
	case 0x100: skip_immed_1b_full(); break;
	case 0x101: clr_direct_1w_full(); break;
	case 0x102: not_direct_1w_full(); break;
	case 0x103: neg_direct_1w_full(); break;
	case 0x104: xch_direct_2w_full(); break;
	case 0x105: dec_direct_1w_full(); break;
	case 0x106: ext_direct_1w_full(); break;
	case 0x107: inc_direct_1w_full(); break;
	case 0x108: shr_immed_or_reg_2w_full(); break;
	case 0x109: shl_immed_or_reg_2w_full(); break;
	case 0x10a: shra_immed_or_reg_2w_full(); break;
	case 0x10c: shrl_immed_or_reg_2w_full(); break;
	case 0x10d: shll_immed_or_reg_2w_full(); break;
	case 0x10e: shral_immed_or_reg_2w_full(); break;
	case 0x10f: norml_direct_2e_full(); break;
	case 0x111: clrb_direct_1b_full(); break;
	case 0x112: notb_direct_1b_full(); break;
	case 0x113: negb_direct_1b_full(); break;
	case 0x114: xchb_direct_2b_full(); break;
	case 0x115: decb_direct_1b_full(); break;
	case 0x116: extb_direct_1b_full(); break;
	case 0x117: incb_direct_1b_full(); break;
	case 0x118: shrb_immed_or_reg_2b_full(); break;
	case 0x119: shlb_immed_or_reg_2b_full(); break;
	case 0x11a: shrab_immed_or_reg_2b_full(); break;
	case 0x120: sjmp_rel11_full(); break;
	case 0x121: sjmp_rel11_full(); break;
	case 0x122: sjmp_rel11_full(); break;
	case 0x123: sjmp_rel11_full(); break;
	case 0x124: sjmp_rel11_full(); break;
	case 0x125: sjmp_rel11_full(); break;
	case 0x126: sjmp_rel11_full(); break;
	case 0x127: sjmp_rel11_full(); break;
	case 0x128: scall_rel11_full(); break;
	case 0x129: scall_rel11_full(); break;
	case 0x12a: scall_rel11_full(); break;
	case 0x12b: scall_rel11_full(); break;
	case 0x12c: scall_rel11_full(); break;
	case 0x12d: scall_rel11_full(); break;
	case 0x12e: scall_rel11_full(); break;
	case 0x12f: scall_rel11_full(); break;
	case 0x130: jbc_brrel8_full(); break;
	case 0x131: jbc_brrel8_full(); break;
	case 0x132: jbc_brrel8_full(); break;
	case 0x133: jbc_brrel8_full(); break;
	case 0x134: jbc_brrel8_full(); break;
	case 0x135: jbc_brrel8_full(); break;
	case 0x136: jbc_brrel8_full(); break;
	case 0x137: jbc_brrel8_full(); break;
	case 0x138: jbs_brrel8_full(); break;
	case 0x139: jbs_brrel8_full(); break;
	case 0x13a: jbs_brrel8_full(); break;
	case 0x13b: jbs_brrel8_full(); break;
	case 0x13c: jbs_brrel8_full(); break;
	case 0x13d: jbs_brrel8_full(); break;
	case 0x13e: jbs_brrel8_full(); break;
	case 0x13f: jbs_brrel8_full(); break;
	case 0x140: and_direct_3w_full(); break;
	case 0x141: and_immed_3w_full(); break;
	case 0x142: and_indirect_3w_full(); break;
	case 0x143: and_indexed_3w_full(); break;
	case 0x144: add_direct_3w_full(); break;
	case 0x145: add_immed_3w_full(); break;
	case 0x146: add_indirect_3w_full(); break;
	case 0x147: add_indexed_3w_full(); break;
	case 0x148: sub_direct_3w_full(); break;
	case 0x149: sub_immed_3w_full(); break;
	case 0x14a: sub_indirect_3w_full(); break;
	case 0x14b: sub_indexed_3w_full(); break;
	case 0x14c: mul_direct_3w_full(); break;
	case 0x14d: mul_immed_3w_full(); break;
	case 0x14e: mul_indirect_3w_full(); break;
	case 0x14f: mul_indexed_3w_full(); break;
	case 0x150: andb_direct_3b_full(); break;
	case 0x151: andb_immed_3b_full(); break;
	case 0x152: andb_indirect_3b_full(); break;
	case 0x153: andb_indexed_3b_full(); break;
	case 0x154: addb_direct_3b_full(); break;
	case 0x155: addb_immed_3b_full(); break;
	case 0x156: addb_indirect_3b_full(); break;
	case 0x157: addb_indexed_3b_full(); break;
	case 0x158: subb_direct_3b_full(); break;
	case 0x159: subb_immed_3b_full(); break;
	case 0x15a: subb_indirect_3b_full(); break;
	case 0x15b: subb_indexed_3b_full(); break;
	case 0x15c: mulb_direct_3e_full(); break;
	case 0x15d: mulb_immed_3e_full(); break;
	case 0x15e: mulb_indirect_3e_full(); break;
	case 0x15f: mulb_indexed_3e_full(); break;
	case 0x160: and_direct_2w_full(); break;
	case 0x161: and_immed_2w_full(); break;
	case 0x162: and_indirect_2w_full(); break;
	case 0x163: and_indexed_2w_full(); break;
	case 0x164: add_direct_2w_full(); break;
	case 0x165: add_immed_2w_full(); break;
	case 0x166: add_indirect_2w_full(); break;
	case 0x167: add_indexed_2w_full(); break;
	case 0x168: sub_direct_2w_full(); break;
	case 0x169: sub_immed_2w_full(); break;
	case 0x16a: sub_indirect_2w_full(); break;
	case 0x16b: sub_indexed_2w_full(); break;
	case 0x16c: mul_direct_2w_full(); break;
	case 0x16d: mul_immed_2w_full(); break;
	case 0x16e: mul_indirect_2w_full(); break;
	case 0x16f: mul_indexed_2w_full(); break;
	case 0x170: andb_direct_2b_full(); break;
	case 0x171: andb_immed_2b_full(); break;
	case 0x172: andb_indirect_2b_full(); break;
	case 0x173: andb_indexed_2b_full(); break;
	case 0x174: addb_direct_2b_full(); break;
	case 0x175: addb_immed_2b_full(); break;
	case 0x176: addb_indirect_2b_full(); break;
	case 0x177: addb_indexed_2b_full(); break;
	case 0x178: subb_direct_2b_full(); break;
	case 0x179: subb_immed_2b_full(); break;
	case 0x17a: subb_indirect_2b_full(); break;
	case 0x17b: subb_indexed_2b_full(); break;
	case 0x17c: mulb_direct_2b_full(); break;
	case 0x17d: mulb_immed_2b_full(); break;
	case 0x17e: mulb_indirect_2b_full(); break;
	case 0x17f: mulb_indexed_2b_full(); break;
	case 0x180: or_direct_2w_full(); break;
	case 0x181: or_immed_2w_full(); break;
	case 0x182: or_indirect_2w_full(); break;
	case 0x183: or_indexed_2w_full(); break;
	case 0x184: xor_direct_2w_full(); break;
	case 0x185: xor_immed_2w_full(); break;
	case 0x186: xor_indirect_2w_full(); break;
	case 0x187: xor_indexed_2w_full(); break;
	case 0x188: cmp_direct_2w_full(); break;
	case 0x189: cmp_immed_2w_full(); break;
	case 0x18a: cmp_indirect_2w_full(); break;
	case 0x18b: cmp_indexed_2w_full(); break;
	case 0x18c: div_direct_2w_full(); break;
	case 0x18d: div_immed_2w_full(); break;
	case 0x18e: div_indirect_2w_full(); break;
	case 0x18f: div_indexed_2w_full(); break;
	case 0x190: orb_direct_2b_full(); break;
	case 0x191: orb_immed_2b_full(); break;
	case 0x192: orb_indirect_2b_full(); break;
	case 0x193: orb_indexed_2b_full(); break;
	case 0x194: xorb_direct_2b_full(); break;
	case 0x195: xorb_immed_2b_full(); break;
	case 0x196: xorb_indirect_2b_full(); break;
	case 0x197: xorb_indexed_2b_full(); break;
	case 0x198: cmpb_direct_2b_full(); break;
	case 0x199: cmpb_immed_2b_full(); break;
	case 0x19a: cmpb_indirect_2b_full(); break;
	case 0x19b: cmpb_indexed_2b_full(); break;
	case 0x19c: divb_direct_2e_full(); break;
	case 0x19d: divb_immed_2e_full(); break;
	case 0x19e: divb_indirect_2w_full(); break;
	case 0x19f: divb_indexed_2w_full(); break;
	case 0x1a0: ld_direct_2w_full(); break;
	case 0x1a1: ld_immed_2w_full(); break;
	case 0x1a2: ld_indirect_2w_full(); break;
	case 0x1a3: ld_indexed_2w_full(); break;
	case 0x1a4: addc_direct_2w_full(); break;
	case 0x1a5: addc_immed_2w_full(); break;
	case 0x1a6: addc_indirect_2w_full(); break;
	case 0x1a7: addc_indexed_2w_full(); break;
	case 0x1a8: subc_direct_2w_full(); break;
	case 0x1a9: subc_immed_2w_full(); break;
	case 0x1aa: subc_indirect_2w_full(); break;
	case 0x1ab: subc_indexed_2w_full(); break;
	case 0x1ac: ldbze_direct_2e_full(); break;
	case 0x1ad: ldbze_immed_2e_full(); break;
	case 0x1ae: ldbze_indirect_2w_full(); break;
	case 0x1af: ldbze_indexed_2w_full(); break;
	case 0x1b0: ldb_direct_2b_full(); break;
	case 0x1b1: ldb_immed_2b_full(); break;
	case 0x1b2: ldb_indirect_2b_full(); break;
	case 0x1b3: ldb_indexed_2b_full(); break;
	case 0x1b4: addcb_direct_2b_full(); break;
	case 0x1b5: addcb_immed_2b_full(); break;
	case 0x1b6: addcb_indirect_2b_full(); break;
	case 0x1b7: addcb_indexed_2b_full(); break;
	case 0x1b8: subcb_direct_2b_full(); break;
	case 0x1b9: subcb_immed_2b_full(); break;
	case 0x1ba: subcb_indirect_2b_full(); break;
	case 0x1bb: subcb_indexed_2b_full(); break;
	case 0x1bc: ldbse_direct_2e_full(); break;
	case 0x1bd: ldbse_immed_2e_full(); break;
	case 0x1be: ldbse_indirect_2w_full(); break;
	case 0x1bf: ldbse_indexed_2w_full(); break;
	case 0x1c0: st_direct_2w_full(); break;
	case 0x1c2: st_indirect_2w_full(); break;
	case 0x1c3: st_indexed_2w_full(); break;
	case 0x1c4: stb_direct_2b_full(); break;
	case 0x1c6: stb_indirect_2b_full(); break;
	case 0x1c7: stb_indexed_2b_full(); break;
	case 0x1c8: push_direct_1w_full(); break;
	case 0x1c9: push_immed_1w_full(); break;
	case 0x1ca: push_indirect_1w_full(); break;
	case 0x1cb: push_indexed_1w_full(); break;
	case 0x1cc: pop_direct_1w_full(); break;
	case 0x1ce: pop_indirect_1w_full(); break;
	case 0x1cf: pop_indexed_1w_full(); break;
	case 0x1d0: jnst_rel8_full(); break;
	case 0x1d1: jnh_rel8_full(); break;
	case 0x1d2: jgt_rel8_full(); break;
	case 0x1d3: jnc_rel8_full(); break;
	case 0x1d4: jnvt_rel8_full(); break;
	case 0x1d5: jnv_rel8_full(); break;
	case 0x1d6: jge_rel8_full(); break;
	case 0x1d7: jne_rel8_full(); break;
	case 0x1d8: jst_rel8_full(); break;
	case 0x1d9: jh_rel8_full(); break;
	case 0x1da: jle_rel8_full(); break;
	case 0x1db: jc_rel8_full(); break;
	case 0x1dc: jvt_rel8_full(); break;
	case 0x1dd: jv_rel8_full(); break;
	case 0x1de: jlt_rel8_full(); break;
	case 0x1df: je_rel8_full(); break;
	case 0x1e0: djnz_rrel8_full(); break;
	case 0x1e3: br_indirect_1n_full(); break;
	case 0x1e7: ljmp_rel16_full(); break;
	case 0x1ef: lcall_rel16_full(); break;
	case 0x1f0: ret_none_full(); break;
	case 0x1f2: pushf_none_full(); break;
	case 0x1f3: popf_none_full(); break;
	case 0x1f7: trap_none_full(); break;
	case 0x1f8: clrc_none_full(); break;
	case 0x1f9: setc_none_full(); break;
	case 0x1fa: di_none_full(); break;
	case 0x1fb: ei_none_full(); break;
	case 0x1fc: clrvt_none_full(); break;
	case 0x1fd: nop_none_full(); break;
	case 0x1ff: rst_none_full(); break;
	case 0x200: fetch_full(); break;
	case 0x201: fetch_noirq_full(); break;
	}
}
