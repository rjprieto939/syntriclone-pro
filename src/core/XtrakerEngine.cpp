#include "core/XtrakerEngine.h"
#include "ui/UiPrefs.h"

#if JUCE_WINDOWS
 #include <windows.h>
#else
 #include <unistd.h>
 #include <signal.h>
 #include <fcntl.h>
 #include <sys/wait.h>
 #include <poll.h>
 #include <cerrno>
#endif

namespace syntri::xtk
{
using namespace juce;

// ============================================================================
// PipeProcess
// ============================================================================
PipeProcess::~PipeProcess() { kill(); closeAll(); }

#if JUCE_WINDOWS
static String quoteArg (const String& a)
{
    if (a.isNotEmpty() && ! a.containsAnyOf (" \t\"")) return a;
    return "\"" + a.replace ("\"", "\\\"") + "\"";
}

bool PipeProcess::start (const File& exe, const StringArray& args, const File& cwd, const StringPairArray& extraEnv, String& error)
{
    SECURITY_ATTRIBUTES sa { sizeof (sa), nullptr, TRUE };
    HANDLE inR = nullptr, inW_ = nullptr, outR_ = nullptr, outW = nullptr, errR_ = nullptr, errW = nullptr;
    if (! CreatePipe (&inR, &inW_, &sa, 0) || ! CreatePipe (&outR_, &outW, &sa, 0) || ! CreatePipe (&errR_, &errW, &sa, 0))
    {
        error = "No se pudieron crear las tuberias del motor";
        return false;
    }
    SetHandleInformation (inW_, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation (outR_, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation (errR_, HANDLE_FLAG_INHERIT, 0);
    for (auto& k : extraEnv.getAllKeys()) SetEnvironmentVariableW (k.toWideCharPointer(), extraEnv[k].toWideCharPointer());
    STARTUPINFOW si {};
    si.cb = sizeof (si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = inR;
    si.hStdOutput = outW;
    si.hStdError = errW;
    PROCESS_INFORMATION pi {};
    String cmd = quoteArg (exe.getFullPathName());
    for (auto& a : args) cmd << " " << quoteArg (a);
    std::wstring wcmd (cmd.toWideCharPointer());
    const BOOL ok = CreateProcessW (nullptr, wcmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                    cwd.isDirectory() ? cwd.getFullPathName().toWideCharPointer() : nullptr, &si, &pi);
    CloseHandle (inR); CloseHandle (outW); CloseHandle (errW);
    if (! ok)
    {
        error = "No se pudo iniciar el motor (" + String ((int) GetLastError()) + "): " + exe.getFullPathName();
        CloseHandle (inW_); CloseHandle (outR_); CloseHandle (errR_);
        return false;
    }
    CloseHandle (pi.hThread);
    proc = pi.hProcess; inW = inW_; outR = outR_; errR = errR_;
    return true;
}

bool PipeProcess::isRunning() const
{
    if (proc == nullptr) return false;
    DWORD c = 0;
    return GetExitCodeProcess ((HANDLE) proc, &c) && c == STILL_ACTIVE;
}

bool PipeProcess::writeLine (const String& line)
{
    std::lock_guard<std::mutex> g (writeLock);
    if (inW == nullptr) return false;
    const auto s = (line + "\n").toStdString();
    DWORD w = 0;
    return WriteFile ((HANDLE) inW, s.data(), (DWORD) s.size(), &w, nullptr) && w == (DWORD) s.size();
}

static int readPipe (void* h, void* d, int max, int timeoutMs)
{
    if (h == nullptr) return 0;
    const auto until = Time::getMillisecondCounter() + (uint32) timeoutMs;
    for (;;)
    {
        DWORD avail = 0;
        if (! PeekNamedPipe ((HANDLE) h, nullptr, 0, nullptr, &avail, nullptr)) return 0;   // cerrada
        if (avail > 0)
        {
            DWORD r = 0;
            if (! ReadFile ((HANDLE) h, d, (DWORD) jmin<int> (max, (int) avail), &r, nullptr)) return 0;
            return (int) r;
        }
        if (Time::getMillisecondCounter() >= until) return -1;
        Sleep (5);
    }
}
int PipeProcess::readOut (void* d, int max, int t) { return readPipe (outR, d, max, t); }
int PipeProcess::readErr (void* d, int max, int t) { return readPipe (errR, d, max, t); }

void PipeProcess::kill()
{
    if (proc != nullptr && isRunning()) { TerminateProcess ((HANDLE) proc, 1); WaitForSingleObject ((HANDLE) proc, 3000); }
    if (proc != nullptr) { DWORD c = 0; if (GetExitCodeProcess ((HANDLE) proc, &c)) code = (int) c; }
}

void PipeProcess::closeAll()
{
    for (void** h : { &inW, &outR, &errR, &proc })
        if (*h != nullptr) { CloseHandle ((HANDLE) *h); *h = nullptr; }
}
#else
bool PipeProcess::start (const File& exe, const StringArray& args, const File& cwd, const StringPairArray& extraEnv, String& error)
{
    int in[2], out[2], err[2];
    if (pipe (in) != 0 || pipe (out) != 0 || pipe (err) != 0) { error = "No se pudieron crear las tuberias del motor"; return false; }
    std::vector<std::string> argStore { exe.getFullPathName().toStdString() };
    for (auto& a : args) argStore.push_back (a.toStdString());
    std::vector<char*> argv;
    for (auto& a : argStore) argv.push_back (a.data());
    argv.push_back (nullptr);
    const auto cwdStr = cwd.getFullPathName().toStdString();
    std::vector<std::pair<std::string, std::string>> env;
    for (auto& k : extraEnv.getAllKeys()) env.push_back ({ k.toStdString(), extraEnv[k].toStdString() });
    const pid_t p = fork();
    if (p < 0) { error = "fork() fallo"; return false; }
    if (p == 0)
    {
        dup2 (in[0], 0); dup2 (out[1], 1); dup2 (err[1], 2);
        for (int fd : { in[0], in[1], out[0], out[1], err[0], err[1] }) close (fd);
        if (! cwdStr.empty()) { [[maybe_unused]] auto r = chdir (cwdStr.c_str()); }
        for (auto& e : env) setenv (e.first.c_str(), e.second.c_str(), 1);
        execvp (argv[0], argv.data());
        _exit (127);
    }
    close (in[0]); close (out[1]); close (err[1]);
    pid = p; inFd = in[1]; outFd = out[0]; errFd = err[0];
    ::signal (SIGPIPE, SIG_IGN);
    return true;
}

bool PipeProcess::isRunning() const
{
    if (pid <= 0) return false;
    int st = 0;
    const pid_t r = waitpid (pid, &st, WNOHANG);
    if (r == 0) return true;
    if (r == pid) const_cast<PipeProcess*> (this)->code = WIFEXITED (st) ? WEXITSTATUS (st) : -1, const_cast<PipeProcess*> (this)->pid = -1;
    return false;
}

bool PipeProcess::writeLine (const String& line)
{
    std::lock_guard<std::mutex> g (writeLock);
    if (inFd < 0) return false;
    const auto s = (line + "\n").toStdString();
    size_t done = 0;
    while (done < s.size())
    {
        const auto w = ::write (inFd, s.data() + done, s.size() - done);
        if (w <= 0) { if (errno == EINTR) continue; return false; }
        done += (size_t) w;
    }
    return true;
}

static int readFd (int fd, void* d, int max, int timeoutMs)
{
    if (fd < 0) return 0;
    pollfd p { fd, POLLIN, 0 };
    const int pr = ::poll (&p, 1, timeoutMs);
    if (pr == 0) return -1;
    if (pr < 0) return errno == EINTR ? -1 : 0;
    ssize_t r;
    do r = ::read (fd, d, (size_t) max); while (r < 0 && errno == EINTR);
    return r > 0 ? (int) r : 0;
}
int PipeProcess::readOut (void* d, int max, int t) { return readFd (outFd, d, max, t); }
int PipeProcess::readErr (void* d, int max, int t) { return readFd (errFd, d, max, t); }

void PipeProcess::kill()
{
    if (pid > 0)
    {
        ::kill (pid, SIGTERM);
        for (int i = 0; i < 30 && isRunning(); ++i) Thread::sleep (100);
        if (pid > 0) { ::kill (pid, SIGKILL); int st = 0; waitpid (pid, &st, 0); pid = -1; }
    }
}

void PipeProcess::closeAll()
{
    for (int* fd : { &inFd, &outFd, &errFd })
        if (*fd >= 0) { close (*fd); *fd = -1; }
}
#endif

// ============================================================================
// Engine
// ============================================================================
class Engine::Reader : public Thread
{
public:
    Reader (Engine& e, bool err) : Thread (err ? "Xtraker stderr" : "Xtraker stdout"), engine (e), isErr (err) {}
    void run() override
    {
        std::string acc;
        char buf[16384];
        while (! threadShouldExit())
        {
            auto* p = engine.proc.get();
            if (p == nullptr) break;
            const int n = isErr ? p->readErr (buf, sizeof (buf)) : p->readOut (buf, sizeof (buf));
            if (n < 0) continue;   // sin datos: vuelve a mirar si hay que salir
            if (n == 0) break;
            acc.append (buf, (size_t) n);
            size_t nl;
            while ((nl = acc.find ('\n')) != std::string::npos)
            {
                const auto line = String::fromUTF8 (acc.data(), (int) nl).trimEnd();
                acc.erase (0, nl + 1);
                if (isErr)
                {
                    std::lock_guard<std::mutex> g (engine.lock);
                    engine.log.add (line);
                    if (engine.log.size() > 400) engine.log.removeRange (0, engine.log.size() - 400);
                }
                else if (line.isNotEmpty()) engine.handleLine (line);
            }
        }
        if (! isErr) engine.handleExit();
    }
    Engine& engine;
    bool isErr;
};

Engine& Engine::get()
{
    static Engine e;
    return e;
}

Engine::~Engine() { stop(); }

File Engine::workDir()
{
    auto d = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("SyntriClonePro").getChildFile ("Xtraker");
    d.createDirectory();
    return d;
}

File Engine::chosenEngineFile() { return File (UiPrefs::get().getValue ("xtrakerEngine")); }
void Engine::setChosenEngineFile (const File& f) { UiPrefs::set ("xtrakerEngine", f.getFullPathName()); }

Engine::Location Engine::locate()
{
    Location l;
   #if JUCE_WINDOWS
    const String exeName = "xtraker-engine.exe";
   #else
    const String exeName = "xtraker-engine";
   #endif
    auto useExe = [&] (const File& exe, const String& src) {
        if (! exe.existsAsFile()) return false;
        l.exe = exe; l.cwd = exe.getParentDirectory(); l.source = src;
        return true;
    };
    // 1) variable de entorno / ruta elegida por el usuario
    if (auto env = SystemStats::getEnvironmentVariable ("XTRAKER_ENGINE", {}); env.isNotEmpty() && useExe (File (env), "XTRAKER_ENGINE")) {}
    else if (useExe (chosenEngineFile(), "elegido")) {}
    else
    {
        // 2) incluido con XStudio (carpeta xtraker-engine junto al programa)
        const auto appDir = File::getSpecialLocation (File::currentExecutableFile).getParentDirectory();
        bool found = useExe (appDir.getChildFile ("xtraker-engine").getChildFile (exeName), "incluido con XStudio")
                     || useExe (appDir.getParentDirectory().getChildFile ("xtraker-engine").getChildFile (exeName), "incluido con XStudio");
       #if JUCE_WINDOWS
        // dentro de otro programa (un VST3 en un DAW): la suite instalada
        if (! found)
            for (auto* hive : { "HKEY_CURRENT_USER", "HKEY_LOCAL_MACHINE" })
                if (const auto at = WindowsRegistry::getValue (String (hive) + "\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{7D3C2B1A-5E44-4C8B-9B1E-5C1A0F5E2D11}_is1\\InstallLocation", {}, WindowsRegistry::WoW64_64bit); at.isNotEmpty() && File::isAbsolutePath (at))
                    if (useExe (File (at).getChildFile ("xtraker-engine").getChildFile (exeName), "incluido con XStudio")) { found = true; break; }
       #endif
        // 3) la app Xtraker instalada (comparte modelos y PyTorch ya descargados)
        if (! found)
        {
            Array<File> roots;
           #if JUCE_WINDOWS
            roots.add (File (SystemStats::getEnvironmentVariable ("LOCALAPPDATA", {})).getChildFile ("Programs").getChildFile ("Xtraker"));
            roots.add (File (SystemStats::getEnvironmentVariable ("ProgramFiles", "C:\\Program Files")).getChildFile ("Xtraker"));
            Array<File> drives;
            File::findFileSystemRoots (drives);
            for (auto& d : drives) { roots.add (d.getChildFile ("Xtraker")); roots.add (d.getChildFile ("XtrakerTest")); }
           #elif JUCE_MAC
            roots.add (File ("/Applications/Xtraker.app/Contents"));
           #endif
            for (auto& r : roots)
                if (useExe (r.getChildFile ("resources").getChildFile ("engine").getChildFile (exeName), "Xtraker instalado (" + r.getFullPathName() + ")")
                    || useExe (r.getChildFile ("Resources").getChildFile ("engine").getChildFile (exeName), "Xtraker instalado (" + r.getFullPathName() + ")"))
                {
                    if (r.getChildFile ("XtrakerData").isDirectory()) l.dataDir = r.getChildFile ("XtrakerData");
                    found = true;
                    break;
                }
        }
        // 4) desarrollo: python -m xtraker_engine (XTRAKER_PYTHON + XTRAKER_SRC)
        if (! found)
        {
            const auto py = SystemStats::getEnvironmentVariable ("XTRAKER_PYTHON", {});
            const auto src = SystemStats::getEnvironmentVariable ("XTRAKER_SRC", {});
            if (py.isNotEmpty() && File (py).existsAsFile() && File (src).getChildFile ("xtraker_engine").isDirectory())
            {
                l.exe = File (py);
                // con las extensiones de XStudio (bateria por piezas) si estan junto al motor
                l.args = File (src).getChildFile ("xstudio_engine.py").existsAsFile() ? StringArray { "xstudio_engine.py" } : StringArray { "-m", "xtraker_engine" };
                l.cwd = File (src);
                l.source = "desarrollo (python)";
            }
        }
    }
    // carpeta de datos: la elegida en Xtraker, o "XtrakerData" junto a XStudio si existe
    if (l.dataDir == File())
    {
        const auto xtrakerDataNear = File::getSpecialLocation (File::currentExecutableFile).getParentDirectory().getChildFile ("XtrakerData");
        if (xtrakerDataNear.isDirectory()) l.dataDir = xtrakerDataNear;
    }
    return l;
}

bool Engine::isRunning() const { return proc != nullptr && proc->isRunning(); }

bool Engine::ensureStarted()
{
    if (isRunning()) return true;
    stop();
    loc = locate();
    if (! loc.valid())
    {
        std::lock_guard<std::mutex> g (lock);
        lastError = "No se encontro el motor de Xtraker. Viene incluido en el instalador de XStudio (carpeta xtraker-engine); "
                    "tambien sirve una instalacion de Xtraker o puedes elegir xtraker-engine.exe a mano.";
        return false;
    }
    StringPairArray env;
    env.set ("PYTHONUNBUFFERED", "1");
    env.set ("PYTHONIOENCODING", "utf-8");
    if (loc.dataDir != File()) env.set ("XTRAKER_DATA_DIR", loc.dataDir.getFullPathName());
    proc = std::make_unique<PipeProcess>();
    String err;
    if (! proc->start (loc.exe, loc.args, loc.cwd, env, err))
    {
        proc.reset();
        std::lock_guard<std::mutex> g (lock);
        lastError = err;
        return false;
    }
    {
        std::lock_guard<std::mutex> g (lock);
        lastError.clear();
        log.add ("== motor iniciado: " + loc.exe.getFullPathName() + " (" + loc.source + ")");
    }
    outReader = std::make_unique<Reader> (*this, false);
    errReader = std::make_unique<Reader> (*this, true);
    outReader->startThread();
    errReader->startThread();
    notifyState();
    return true;
}

void Engine::stop()
{
    if (proc != nullptr) proc->kill();   // al morir el proceso, las tuberias dan fin de archivo y los lectores terminan
    for (auto* t : { outReader.get(), errReader.get() })
        if (t != nullptr) t->stopThread (5000);
    outReader.reset();
    errReader.reset();
    proc.reset();
    ready = false;
}

void Engine::deliver (std::function<void()> fn)
{
    if (syncMode.load() || MessageManager::getInstanceWithoutCreating() == nullptr) fn();
    else MessageManager::callAsync (std::move (fn));
}

void Engine::notifyState()
{
    if (onStateChanged) deliver ([this] { if (onStateChanged) onStateChanged(); });
}

void Engine::handleLine (const String& line)
{
    const auto msg = JSON::parse (line);
    if (! msg.isObject()) return;
    if (msg.hasProperty ("event"))
    {
        const auto ev = msg["event"].toString();
        if (ev == "ready")
        {
            { std::lock_guard<std::mutex> g (lock); version = msg["data"]["version"].toString(); }
            ready = true;
            notifyState();
            return;
        }
        const int id = (int) msg["id"];
        ProgressFn fn;
        {
            // el motor puede mandar cientos de avisos por segundo: a la interfaz le llegan como mucho ~12 por segundo
            // (siempre pasan los cambios de etapa y el 100 %), asi la cola de mensajes no se llena y la pantalla no se traba
            std::lock_guard<std::mutex> g (lock);
            if (auto it = pending.find (id); it != pending.end())
            {
                const double now = Time::getMillisecondCounterHiRes();
                const auto data = msg["data"];
                const String stage = data["stage"].toString();
                const double pct = (double) data.getProperty ("pct", 0.0);
                if (now - it->second.lastProgress >= 80.0 || stage != it->second.lastStage || pct >= 100.0)
                {
                    it->second.lastProgress = now;
                    it->second.lastStage = stage;
                    fn = it->second.onProgress;
                }
            }
        }
        if (fn) { auto data = msg["data"]; deliver ([fn, data] { fn (data); }); }
        return;
    }
    if (! msg.hasProperty ("id")) return;
    const int id = (int) msg["id"];
    Pending p;
    {
        std::lock_guard<std::mutex> g (lock);
        auto it = pending.find (id);
        if (it == pending.end()) return;
        p = std::move (it->second);
        pending.erase (it);
    }
    String err;
    var result;
    if (msg.hasProperty ("error")) err = msg["error"]["message"].toString();
    else result = msg["result"];
    if (p.onResult) deliver ([fn = p.onResult, result, err] { fn (result, err); });
}

void Engine::handleExit()
{
    ready = false;
    std::map<int, Pending> lost;
    {
        std::lock_guard<std::mutex> g (lock);
        lost.swap (pending);
        String tail;
        for (int i = jmax (0, log.size() - 12); i < log.size(); ++i) tail << log[i] << "\n";
        lastError = "El motor de Xtraker se cerro." + (tail.isNotEmpty() ? "\n" + tail : String());
    }
    for (auto& [id, p] : lost)
        if (p.onResult) deliver ([fn = p.onResult] { fn ({}, "El motor de Xtraker se cerro durante la operacion."); });
    notifyState();
}

int Engine::call (const String& method, const var& params, ResultFn onResult, ProgressFn onProgress)
{
    const int id = nextId++;
    if (! ensureStarted())
    {
        const auto e = getLastError();
        if (onResult) deliver ([onResult, e] { onResult ({}, e); });
        return -1;
    }
    {
        std::lock_guard<std::mutex> g (lock);
        pending[id] = { method, std::move (onResult), std::move (onProgress) };
    }
    auto* o = new DynamicObject();
    o->setProperty ("id", id);
    o->setProperty ("method", method);
    o->setProperty ("params", params.isVoid() ? var (new DynamicObject()) : params);
    if (! proc->writeLine (JSON::toString (var (o), true)))
    {
        Pending p;
        {
            std::lock_guard<std::mutex> g (lock);
            p = std::move (pending[id]);
            pending.erase (id);
        }
        if (p.onResult) deliver ([fn = p.onResult] { fn ({}, "No se pudo enviar la orden al motor de Xtraker."); });
        return -1;
    }
    return id;
}

void Engine::cancel (int id)
{
    if (id <= 0 || proc == nullptr) return;
    auto* params = new DynamicObject();
    params->setProperty ("target", id);
    call ("cancel", var (params), {});
}

var Engine::callSync (const String& method, const var& params, int timeoutMs, String& error, ProgressFn onProgress)
{
    struct State { WaitableEvent done; var result; String error; };
    auto st = std::make_shared<State>();
    const bool prev = syncMode.exchange (true);
    call (method, params, [st] (const var& r, const String& e) { st->result = r; st->error = e; st->done.signal(); }, std::move (onProgress));
    const bool ok = st->done.wait (timeoutMs);
    syncMode = prev;
    if (! ok) { error = "Sin respuesta del motor en " + String (timeoutMs / 1000) + " s (" + method + ")"; return {}; }
    error = st->error;
    return st->result;
}

String Engine::getLastError() const { std::lock_guard<std::mutex> g (lock); return lastError; }
String Engine::getVersion() const { std::lock_guard<std::mutex> g (lock); return version; }
String Engine::getLogTail (int n) const
{
    std::lock_guard<std::mutex> g (lock);
    String s;
    for (int i = jmax (0, log.size() - n); i < log.size(); ++i) s << log[i] << "\n";
    return s;
}

// ============================================================================
bool writeWav32 (const File& f, const AudioBuffer<float>& b, double rate)
{
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    std::unique_ptr<OutputStream> os (f.createOutputStream());
    if (os == nullptr) return false;
    WavAudioFormat wav;
    std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, (unsigned int) jmax (1, b.getNumChannels()), 32, {}, 0));
    if (w == nullptr) return false;
    os.release();
    return w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

bool readAudio (const File& f, AudioBuffer<float>& b, double& rate)
{
    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) return false;
    b.setSize ((int) jlimit (1u, 2u, r->numChannels), (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
    rate = r->sampleRate;
    return true;
}
}
