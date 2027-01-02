// license:BSD-3-Clause
// copyright-holders:Aaron Giles
/**********************************************************************************************
 *
 *   Ensoniq ES5506 (OTTO) - adaptado de MAME (src/devices/sound/es5506.*, licencia BSD-3-Clause,
 *   autor original Aaron Giles) para funcionar fuera del marco de MAME dentro de ASR10-Studio.
 *   Cambios: sin dispositivos/streams de MAME; memoria de muestras, IRQ, puerto A/D y la
 *   generacion de muestras se conectan con funciones.
 *
 **********************************************************************************************/
#pragma once
#include "core/StateIO.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <vector>

namespace asr10
{
    class Es5506
    {
    public:
        using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;
        using s8 = int8_t; using s16 = int16_t; using s32 = int32_t; using s64 = int64_t; using offs_t = uint32_t;

        explicit Es5506 (u32 clock = 16000000, int channels = 4);
        void reset();
        u8 read (offs_t offset);
        void write (offs_t offset, u8 data);
        /** Genera numSamples tramas de 2 * canales muestras de 20 bits con signo. */
        void generate_samples (int32_t* out, int numSamples);
        int sampleRate() const { return (int) ((clock24 != 0 && m_active_voices == 23 ? clock24 : m_master_clock) / (16 * (m_active_voices + 1))); }
        u32 clock24 = 0;      // segundo reloj: la ASR-10 pasa a el con los efectos de 44,1 kHz (24 voces)
        /** Depuracion: voces que no estan paradas. */
        template <typename F> void forEachVoice (F f) const { for (int v = 0; v < 32; ++v) f (v, m_voice[v].control, (unsigned long long) m_voice[v].start, (unsigned long long) m_voice[v].end, (unsigned long long) m_voice[v].accum, m_voice[v].lvol, m_voice[v].rvol, (unsigned long long) m_voice[v].freqcount, m_voice[v].k1, m_voice[v].k2); }
        int channels() const { return m_channels; }

        std::function<u16 (int voice, int bank, u32 wordAddress)> readMemory;   // memoria de muestras (palabras de 16 bits)
        std::function<void (int)> irqCb;
        std::function<u16()> readPort;          // conversor A/D de ruedas y deslizadores (10 bits)
        std::function<void()> sync;             // generar hasta "ahora" antes de tocar registros
        std::function<void (int)> onRateChanged;

        void serialize (StateIO& s)
        {
            s.tag (0x4F54544F);
            s.all (m_sample_rate, m_current_page, m_active_voices, m_mode, m_irqv, m_voice_index, m_voice, m_write_latch, m_read_latch,
                   m_wst, m_wend, m_lrend);
        }
    private:
        enum { LP3 = 1, LP4 = 2, LP_MASK = LP3 | LP4 };
        const s8 VOLUME_ACC_BIT = 20;
        const s8 ADDRESS_FRAC_BIT = 11;
        const s8 VOLUME_BIT_ES5506 = 16;
        const s8 ADDRESS_INTEGER_BIT_ES5506 = 21;
        const s8 ADDRESS_FRAC_BIT_ES5506 = 11;

        struct es550x_voice
        {
            u32 control = 0; u64 freqcount = 0; u64 start = 0; u32 lvol = 0; u64 end = 0; u32 lvramp = 0;
            u64 accum = 0; u32 rvol = 0; u32 rvramp = 0; u32 ecount = 0; u32 k2 = 0; u32 k2ramp = 0;
            u32 k1 = 0; u32 k1ramp = 0; s32 o4n1 = 0; s32 o3n1 = 0; s32 o3n2 = 0; s32 o2n1 = 0; s32 o2n2 = 0;
            s32 o1n1 = 0; u64 exbank = 0; u8 index = 0; u8 filtcount = 0;
        };

        void update_irq_state();
        void update_internal_irq_state();
        void compute_tables (u32 total_volume_bit = 16, u32 exponent_bit = 4, u32 mantissa_bit = 8);
        void get_accum_mask (u32 address_integer = 21, u32 address_frac = 11);

        u32 get_bank (u32 control) { return (control >> 14) & 3; }
        u32 get_ca (u32 control) { return (control >> 10) & 7; }
        u32 get_lp (u32 control) { return (control >> 8) & LP_MASK; }

        template <typename T, typename U> T lshift_signed (T val, U shift) { return (shift >= 0) ? val << shift : val >> (-shift); }
        template <typename T, typename U> T rshift_signed (T val, U shift) { return (shift >= 0) ? val >> shift : val << (-shift); }
        u64 get_volume (u32 volume) { return m_volume_lookup[rshift_signed<u32, s8> (volume, m_volume_shift)]; }
        u64 get_address_acc_shifted_val (u64 val, int bias = 0) { return lshift_signed<u64, s8> (val, (s8) (m_address_acc_shift - bias)); }
        u64 get_address_acc_res (u64 val, int bias = 0) { return rshift_signed<u64, s8> (val, (s8) (m_address_acc_shift - bias)); }
        u64 get_integer_addr (u64 accum, s32 bias = 0) { return ((accum + ((u64) bias << ADDRESS_FRAC_BIT)) & m_address_acc_mask) >> ADDRESS_FRAC_BIT; }
        s64 get_sample (s32 sample, u32 volume) { return rshift_signed<s64, s8> ((s64) sample * (s64) get_volume (volume), (s8) m_volume_acc_shift); }

        s32 interpolate (s32 sample1, s32 sample2, u64 accum);
        void apply_filters (es550x_voice* voice, s32& sample);
        u8 filter_shift() { return 1; }
        void update_envelopes (es550x_voice* voice);
        void check_for_end_forward (es550x_voice* voice, u64& accum);
        void check_for_end_reverse (es550x_voice* voice, u64& accum);
        void generate_ulaw (es550x_voice* voice, s32* dest);
        void generate_pcm (es550x_voice* voice, s32* dest);
        void generate_irq (es550x_voice* voice, int v);
        void update_index (es550x_voice* voice) { m_voice_index = voice->index; }
        u16 read_sample (es550x_voice* voice, offs_t addr) { update_index (voice); return readMemory ? readMemory ((int) voice->index, (int) get_bank (voice->control), addr & 0x1FFFFF) : 0; }

        void reg_write_low (es550x_voice* voice, offs_t offset, u32 data);
        void reg_write_high (es550x_voice* voice, offs_t offset, u32 data);
        void reg_write_test (es550x_voice* voice, offs_t offset, u32 data);
        u32 reg_read_low (es550x_voice* voice, offs_t offset);
        u32 reg_read_high (es550x_voice* voice, offs_t offset);
        u32 reg_read_test (es550x_voice* voice, offs_t offset);

        int m_sample_rate = 0;
        u32 m_master_clock = 0;
        s8 m_address_acc_shift = 0;
        u64 m_address_acc_mask = 0;
        s8 m_volume_shift = 0;
        s64 m_volume_acc_shift = 0;
        u8 m_current_page = 0;
        u8 m_active_voices = 0x1f;
        u16 m_mode = 0;
        u8 m_irqv = 0x80;
        u32 m_voice_index = 0;
        es550x_voice m_voice[32];
        std::vector<s16> m_ulaw_lookup;
        std::vector<u32> m_volume_lookup;
        int m_channels = 4;
        u32 m_write_latch = 0, m_read_latch = 0;
        u8 m_wst = 0, m_wend = 0, m_lrend = 0;
    };
}
