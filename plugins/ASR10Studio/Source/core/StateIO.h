#pragma once
// Estado guardado de la maquina (proyectos .xs10): un mismo recorrido de miembros sirve para guardar y cargar.
#include <cstdint>
#include <cstring>
#include <deque>
#include <string>
#include <type_traits>
#include <vector>

namespace asr10
{
    struct StateIO
    {
        StateIO (std::vector<uint8_t>& b, bool save) : buf (b), saving (save) {}
        std::vector<uint8_t>& buf;
        bool saving;
        size_t pos = 0;
        bool ok = true;

        void bytes (void* p, size_t n)
        {
            if (saving) { auto* b = (const uint8_t*) p; buf.insert (buf.end(), b, b + n); return; }
            if (! ok || pos + n > buf.size()) { ok = false; return; }
            std::memcpy (p, buf.data() + pos, n);
            pos += n;
        }
        template <typename T> void io (T& v) { static_assert (std::is_trivially_copyable_v<T>); bytes (&v, sizeof (T)); }
        template <typename T, typename... R> void all (T& v, R&... rest) { io (v); if constexpr (sizeof... (rest) > 0) all (rest...); }
        template <typename T> void vec (std::vector<T>& v)
        {
            uint64_t n = v.size(); io (n);
            if (! saving) { if (! ok || n > (1ull << 30)) { ok = false; return; } v.resize ((size_t) n); }
            if (n) bytes (v.data(), (size_t) n * sizeof (T));
        }
        template <typename T> void deq (std::deque<T>& d)
        {
            uint64_t n = d.size(); io (n);
            if (saving) { for (auto& x : d) io (x); return; }
            if (! ok || n > (1ull << 24)) { ok = false; return; }
            d.clear();
            for (uint64_t i = 0; i < n; ++i) { T x {}; io (x); d.push_back (x); }
        }
        void str (std::string& s)
        {
            uint64_t n = s.size(); io (n);
            if (! saving) { if (! ok || n > 4096) { ok = false; return; } s.resize ((size_t) n); }
            if (n) bytes (s.data(), (size_t) n);
        }
        void tag (uint32_t t)   // marca de seccion: detecta archivos de otra version
        {
            uint32_t v = t; io (v);
            if (! saving && v != t) ok = false;
        }
    };
}
