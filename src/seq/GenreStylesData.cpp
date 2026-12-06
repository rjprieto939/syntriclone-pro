#include "seq/GenreStyles.h"

/* Estilos de fabrica. Todo esta escrito aqui: ritmos y progresiones tipicas de cada genero o escena
   (conocimiento musical general), sin melodias, letras ni grabaciones de nadie. Los nombres describen
   el estilo; no usan nombres de artistas.

   Pasos: 16 por compas (semicorcheas). Bateria: X acento, x golpe, O medio, o fantasma, . silencio.
   Instrumentos (relativo al acorde del momento): x fundamental (bajo) o acorde (teclas), 1-8 grados
   (1 fundamental, 3 tercera, 5 quinta, 6 sexta, 7 septima menor, 8 octava), l octava abajo,
   < nota de paso cromatica hacia el acorde siguiente, > nota de paso por arriba, c acorde,
   h acorde agudo, w acorde con la fundamental, r power chord, m montuno (octavas), a/d arpegio,
   t segunda voz (tercera y quinta), p q u v golpes de percusion, - mantener, . silencio.
   Mayusculas = acento. Instrumentos: "tipo|preset" con alternativas separadas por ';'. */

namespace syntri::seq
{
using namespace juce;

namespace
{
    // ---- cadenas de efectos (id del insert nativo: parametro=valor; tiempos de delay a tempo)
    const char* DR_URB   = "eq:hpf=28,lowGain=2,m1Freq=350,m1Gain=-2,m2Freq=5000,m2Gain=2;comp:thresh=-16,ratio=4,attack=6,release=90,makeup=3";
    const char* DR_PUNCH = "eq:hpf=30,lowGain=3,m1Freq=400,m1Gain=-3,highGain=2;comp:thresh=-18,ratio=4,attack=10,release=110,makeup=4;saturation:model=0,drive=4,tone=0.1,mix=60";
    const char* DR_ROOM  = "comp:thresh=-20,ratio=3,attack=15,release=150,makeup=3;eq:hpf=35,m1Freq=450,m1Gain=-2,m2Freq=4000,m2Gain=2;reverb:room=35,damp=50,wet=12";
    const char* DR_ROCK  = "comp:thresh=-20,ratio=4,attack=12,release=120,makeup=4,mix=70;eq:hpf=35,lowGain=3,m1Freq=400,m1Gain=-4,m2Freq=4500,m2Gain=3;reverb:room=45,damp=45,wet=14";
    const char* DR_METAL = "gate:thresh=-42,range=40;comp:thresh=-18,ratio=5,attack=5,release=80,makeup=4;eq:hpf=40,lowGain=3,m1Freq=450,m1Gain=-5,m2Freq=5000,m2Gain=4";
    const char* DR_VINT  = "saturation:model=0,drive=8,tone=-0.3,mix=100;comp:thresh=-18,ratio=3,attack=20,release=200,makeup=2;filter:type=0,freq=10000";
    const char* DR_SP    = "saturation:model=1,drive=7,tone=-0.2,mix=80;comp:thresh=-20,ratio=4,attack=10,release=100,makeup=4";
    const char* DR_LATIN = "eq:hpf=35,m2Freq=3500,m2Gain=2;comp:thresh=-18,ratio=2.5,attack=15,release=120,makeup=2;reverb:room=40,damp=40,wet=14";
    const char* DR_REGGAE= "eq:hpf=30,lowGain=2,highGain=-1;comp:thresh=-18,ratio=3,attack=20,release=150,makeup=2;reverb:room=45,damp=55,wet=12";
    const char* DR_DUB   = "comp:thresh=-18,ratio=3,attack=20,release=150,makeup=2;delay:timeL=d8,timeR=q,fb=45,mix=18,hicut=3500;reverb:room=65,damp=50,wet=18";
    const char* DR_EDM   = "eq:hpf=25,lowGain=3,m1Freq=300,m1Gain=-3,highGain=2;comp:thresh=-14,ratio=4,attack=3,release=60,makeup=3";
    const char* DR_JAZZ  = "comp:thresh=-24,ratio=2,attack=25,release=200,makeup=2;reverb:room=40,damp=60,wet=16";

    const char* B_SUB    = "eq:hpf=25,lowGain=2,m1Freq=250,m1Gain=-2;comp:thresh=-20,ratio=4,attack=5,release=80,makeup=3;saturation:model=3,drive=4,mix=40";
    const char* B_ROUND  = "comp:thresh=-20,ratio=4,attack=10,release=100,makeup=3;eq:hpf=30,lowGain=2,m1Freq=700,m1Gain=-2";
    const char* B_DUB    = "eq:hpf=30,lowGain=4,highFreq=3000,highGain=-8;comp:thresh=-20,ratio=5,attack=15,release=120,makeup=4";
    const char* B_ROCK   = "preamp:model=1,drive=10,out=-6;comp:thresh=-18,ratio=4,attack=8,release=90,makeup=3;eq:hpf=35,m1Freq=800,m1Gain=2";
    const char* B_TAPE   = "saturation:model=0,drive=6,tone=-0.3;comp:thresh=-20,ratio=3,attack=15,release=120,makeup=2";

    const char* K_PIANO  = "eq:hpf=90,m1Freq=300,m1Gain=-2,m2Freq=3000,m2Gain=1;comp:thresh=-20,ratio=2.5,attack=15,release=150,makeup=2;reverb:room=50,damp=45,wet=18";
    const char* K_EP     = "eq:hpf=100;chorus:rate=0.5,depth=25,mix=30;reverb:room=45,wet=15";
    const char* K_PLUCK  = "eq:hpf=200;delay:timeL=d8,timeR=q,fb=30,mix=20,hicut=5000;reverb:room=50,wet=15";
    const char* K_PAD    = "eq:hpf=180;chorus:rate=0.4,depth=30,mix=35;reverb:room=80,damp=40,wet=35";
    const char* K_ORGAN  = "eq:hpf=120,m2Freq=2500,m2Gain=1;chorus:rate=6,depth=20,mix=35;reverb:room=35,wet=10";
    const char* K_SKANK  = "eq:hpf=250,m2Freq=2500,m2Gain=3;delay:timeL=d8,timeR=d8,fb=25,mix=14,hicut=4000;reverb:room=40,wet=12";
    const char* K_DUB    = "eq:hpf=250;delay:timeL=d8,timeR=q,fb=55,mix=32,hicut=3000;reverb:room=75,damp=50,wet=28";
    const char* K_STR    = "eq:hpf=150,highGain=-1;reverb:room=75,damp=45,wet=30";
    const char* G_DIST   = "preamp:model=1,drive=34,low=2,high=1,out=-14;eq:hpf=90,m1Freq=500,m1Gain=-3,m2Freq=2500,m2Gain=3,highFreq=9000,highGain=-4;comp:thresh=-18,ratio=3,makeup=2";
    const char* G_CRUNCH = "preamp:model=0,drive=20,out=-10;eq:hpf=90,m2Freq=2200,m2Gain=2;reverb:room=35,wet=10";
    const char* G_CLEAN  = "comp:thresh=-20,ratio=3,makeup=2;chorus:rate=0.6,depth=20,mix=25;reverb:room=40,wet=15";
    const char* BRASS    = "eq:hpf=150,m2Freq=3000,m2Gain=2;comp:thresh=-16,ratio=3,attack=10,release=100,makeup=2;reverb:room=45,damp=40,wet=18";
    const char* PERC     = "eq:hpf=60,m2Freq=4000,m2Gain=1;reverb:room=40,damp=45,wet=12";

    const char* M_URB    = "comp:thresh=-10,ratio=2,attack=30,release=200,makeup=1;limiter:input=4,ceiling=-0.3";
    const char* M_TAPE   = "saturation:model=0,drive=3,tone=-0.1,mix=100;comp:thresh=-12,ratio=2,attack=30,release=250,makeup=1;limiter:input=2,ceiling=-0.5";
    const char* M_LOUD   = "comp:thresh=-12,ratio=3,attack=20,release=150,makeup=2;limiter:input=5,ceiling=-0.3";
    const char* M_SOFT   = "comp:thresh=-14,ratio=1.8,attack=40,release=300,makeup=1;limiter:input=2,ceiling=-0.8";

    // ---- instrumentos (con alternativas si un motor no esta disponible)
    const char* I_BASS_E   = "cuerdas|Bajo electrico (dedos);ws|Bajo: Sinte redondo";
    const char* I_BASS_PICK= "cuerdas|Bajo electrico (pua);ob8|BAJO - Bajo OB 4 polos";
    const char* I_BASS_SLAP= "cuerdas|Bajo electrico (slap);la|Bajo slap digital";
    const char* I_BABY     = "cuerdas|Baby bass (salsa);latinws|BAJO - Tumbao tropical";
    const char* I_UPRIGHT  = "cuerdas|Contrabajo (pizzicato);ws|Bajo: Acustico pulsado";
    const char* I_FRETLESS = "cuerdas|Bajo electrico (fretless);ws|Bajo: Fretless sintetico";
    const char* I_GTR_DIST = "cuerdas|Guitarra electrica distorsionada;ob8|POLY - Acordes OB (estilo 80s)";
    const char* I_GTR_CRUNCH="cuerdas|Guitarra electrica crunch;ob8|POLY - Teclas brillantes";
    const char* I_GTR_CLEAN= "cuerdas|Guitarra electrica limpia;pluck|Pluck clasico (FL)";
    const char* I_GTR_AC   = "cuerdas|Guitarra acustica (acero);pluck|Guitarra de nylon";
    const char* I_NYLON    = "cuerdas|Guitarra de nylon;pluck|Guitarra de nylon";
    const char* I_REQUINTO = "cuerdas|Requinto;pluck|Guitarra de nylon";
    const char* I_CUATRO   = "cuerdas|Cuatro puertorriqueno;pluck|Cuatro (doble cuerda)";
    const char* I_TRES     = "cuerdas|Tres cubano;latinws|GUITARRA - Cuatro / tres";
    const char* I_PIANO    = "ws|Piano: Gran piano brillante";
    const char* I_PIANO_S  = "ws|Piano: Suave";
    const char* I_EP       = "ws|E.Piano: Suitcase calido";
    const char* I_EP80     = "ws|E.Piano: Tine de los 80";
    const char* I_ORGAN    = "ws|Organo: Rock completo";
    const char* I_BUBBLE   = "latinws|TECLAS - Organo bubble (reggae)";
    const char* I_SKANK    = "latinws|TECLAS - Skank (stab de reggae)";
    const char* I_STRINGS  = "arco|Ensemble de cuerdas;ws|Cuerdas: Ensemble";
    const char* I_STR_SLOW = "arco|Cuerdas legato lentas;ws|Cuerdas: Sinfonicas lentas";
    const char* I_STR_STAC = "arco|Cuerdas staccato;ws|Cuerdas: Pizzicato";
    const char* I_BRASS    = "vientos|Seccion de metales (salsa);latinws|METALES - Brass stab salsa";
    const char* I_BRASS_SKA= "vientos|Seccion de metales (ska);latinws|METALES - Trompetas";
    const char* I_BRASS_FNK= "vientos|Seccion de metales (funk);ws|Metales: Seccion brillante";
    const char* I_TRUMPET  = "vientos|Trompeta;latinws|METALES - Trompetas";
    const char* I_SAX      = "vientos|Saxo tenor;ws|Metales: Trompas suaves";
    const char* I_ACCORDION= "vientos|Acordeon;latinws|ACORDEON - Merengue / vallenato";
    const char* I_BANDONEON= "vientos|Bandoneon;latinws|ACORDEON - Bandoneon";
    const char* I_FLUTE    = "vientos|Flauta;latinws|LEAD - Flauta de pan";
    const char* I_HARMONICA= "vientos|Armonica;ob8|LEAD - Silbido";
    const char* I_CHOIR    = "ws|Coro: Aahs";
    const char* I_PAD      = "ws|Pad: Calido";
    const char* I_PAD_ICE  = "ws|Pad: Hielo";
    const char* I_SUB808   = "bass303|Sub 808 (seno puro)";
    const char* I_SUBREG   = "latinws|BAJO - 808 con glide (reggaeton);bass303|Sub reggaeton";
    const char* I_DEMBOWB  = "latinws|BAJO - Sub dembow";
    const char* I_DUBBASS  = "latinws|BAJO - Dub reggae redondo";
    const char* I_DHBASS   = "latinws|BAJO - Dancehall sierra";
    const char* I_RPLUCK   = "latinws|PLUCK - Reggaeton pluck";

    const char* P_CONGAS   = "percus|Congas";
    const char* P_BONGOS   = "percus|Bongos";
    const char* P_TIMBALES = "percus|Timbales";
    const char* P_GUIRA    = "percus|Guira";
    const char* P_TAMBORA  = "percus|Tambora";
    const char* P_GUIRO    = "percus|Guiro";
    const char* P_MARACAS  = "percus|Maracas";
    const char* P_PANDEROS = "percus|Panderos de plena";
    const char* P_BARRILES = "percus|Barriles de bomba";
    const char* P_COWBELL  = "percus|Campana de mano";
    const char* P_CLAVES   = "percus|Claves";
    const char* P_SHEKERE  = "percus|Chekere";
    const char* P_DJEMBE   = "percus|Djembe";
    const char* P_SURDO    = "percus|Surdo";
    const char* P_AGOGO    = "percus|Agogo";
    const char* P_STEEL    = "percus|Steel drum";
    const char* P_TAMB     = "percus|Pandereta";

    struct B
    {
        GenreStyle s;
        B (const char* fam, const char* name, double bpm, int swing, int key, const char* chords, const char* structure)
        {
            s.family = fam; s.name = name; s.bpm = bpm; s.swing = swing; s.key = key; s.chords = chords; s.structure = structure;
        }
        B& hint (const char* h) { s.hint = h; return *this; }
        B& kit (const char* k, const char* fx) { s.kit = k; s.drumFx = fx; return *this; }
        B& d (const char* role, const char* steps) { s.drums.push_back ({ role, steps }); return *this; }
        B& part (const char* name, const char* inst, const char* pat, const char* fx, int oct = 0, float vol = 0.8f, float pan = 0.0f, const char* sec = "BC")
        {
            GenrePart p;
            p.name = name; p.instrument = inst; p.pattern = pat; p.fx = fx; p.octave = oct; p.volume = vol; p.pan = pan; p.sections = sec;
            s.parts.push_back (p);
            return *this;
        }
        B& master (const char* fx) { s.masterFx = fx; return *this; }
    };
}

std::vector<GenreStyle> makeGenreStyles()
{
    std::vector<GenreStyle> v;
    auto add = [&v] (B& b) { v.push_back (b.s); };

    // =========================================================================================
    // URBANO
    {
        B b ("Urbano", "Reggaeton clasico (dembow)", 92, 50, 9, "i bVI bIII bVII", "Reggaeton");
        b.hint ("El dembow de siempre: bombo en negras, aro en el 3-3-2, sub y pluck en La menor.")
         .kit ("latin:0", DR_URB)
         .d ("kick", "x...x...x...x...").d ("rim", "...x..x....x..x.").d ("ch", "x.o.x.o.x.o.x.o.").d ("shaker", "..x...x...x...x.")
         .d ("timbal", "................................................................................................x.x.xxXX")
         .part ("Bajo", I_DEMBOWB, "x-.x..x.x-.x..x.", B_SUB, 0, 0.85f)
         .part ("Pluck", I_RPLUCK, "c..c..c...c..c..", K_PLUCK, 0, 0.6f, 0.15f, "BICX")
         .part ("Pad", I_PAD, "c---------------", K_PAD, 0, 0.35f, -0.1f, "ICX")
         .master (M_URB);
        add (b);
    }
    {
        B b ("Urbano", "Underground boricua de los 90", 96, 54, 2, "i i iv v", "Reggaeton");
        b.hint ("La escena de los mixtapes: caja de MPC cruda, timbales, cortes de raggamuffin y bajo sinte.")
         .kit ("latin:2", DR_SP)
         .d ("kick", "x...x...x...x...").d ("snare", "...x..x....x..x.").d ("ch", "x.x.x.x.x.x.x.x.").d ("conga", "..x...x...xx..x.")
         .d ("timbal", "...............................x.......................x.x.x.XX").d ("guiro", "x.xxx.xxx.xxx.xx")
         .part ("Bajo", "ob8|BAJO - Sub con pulso;bass303|Sub reggaeton", "x..x..x.x..x..x.", B_SUB, 0, 0.85f)
         .part ("Teclas", "ob8|METALES - Stab de metales 80s", "c.......c..c....", K_SKANK, 0, 0.55f, 0.1f, "BCX")
         .part ("Cuerdas", I_STRINGS, "c---------------", K_STR, 0, 0.4f, -0.15f, "ICX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Urbano", "Reggaeton 2000s (perreo clasico)", 96, 50, 4, "i bVI bVII i", "Reggaeton");
        b.hint ("Perreo de principios de los 2000: dembow lleno, timbal de remate, sinte de metales y bajo con glide.")
         .kit ("latin:0", DR_URB)
         .d ("kick", "x...x...x...x...").d ("rim", "...x..x....x..x.").d ("snare", "...x..x....x..x.").d ("ch", "xxx.xxx.xxx.xxx.")
         .d ("oh", "..............x.").d ("timbal", "..............................xx")
         .part ("Bajo", I_SUBREG, "x..x..x.x..x..x.", B_SUB, 0, 0.85f)
         .part ("Metales", "ob8|METALES - Stab de metales 80s", "c..c..c.........", BRASS, 0, 0.55f, 0.15f, "CX")
         .part ("Sinte", "latinws|LEAD - Sierra reggaeton", "a.a.a.a.a.a.a.a.", K_PLUCK, 0, 0.45f, -0.15f, "BIC")
         .master (M_URB);
        add (b);
    }
    {
        B b ("Urbano", "Reggaeton 2004-2006 (cuerdas y piano)", 95, 50, 2, "i bVI bIII bVII", "Reggaeton");
        b.hint ("La era de los duos productores: cuerdas dramaticas, piano en ostinato, guitarra de bachata y dembow brillante.")
         .kit ("latin:1", DR_URB)
         .d ("kick", "x...x...x...x...").d ("rim", "...x..x....x..x.").d ("ch", "x.x.x.x.x.x.x.x.").d ("clap", "....x.......x...")
         .d ("bongo", "..x...x...x...x.").d ("timbal", "............................xxXX")
         .part ("Bajo", I_SUBREG, "x--x..x.x--x..x.", B_SUB, 0, 0.85f)
         .part ("Piano", I_PIANO, "a.a.a.a.a.a.a.a.", K_PIANO, 0, 0.55f, 0.1f, "BICX")
         .part ("Cuerdas", I_STR_STAC, "c..c..c.c..c..c.", K_STR, 0, 0.5f, -0.2f, "CX")
         .part ("Guitarra", I_REQUINTO, "a.a.a.a.a.a.a.a.", G_CLEAN, 1, 0.4f, 0.25f, "C")
         .master (M_URB);
        add (b);
    }
    {
        B b ("Urbano", "Reggaeton perreo moderno", 94, 50, 1, "i bVI bVII i", "Reggaeton");
        b.hint ("Perreo actual: 808 largo con glide, bombo en negras, charles en tresillos y pluck oscuro.")
         .kit ("latin:1", DR_URB)
         .d ("kick", "x...x...x...x...").d ("rim", "...x..x....x..x.").d ("clap", "....x.......x...").d ("ch", "x.xxx.x.x.xxx.xx")
         .d ("oh", "......x.......x.").d ("shaker", "..x...x...x...x.")
         .part ("808", I_SUBREG, "x-----.x..x-x---", B_SUB, 0, 0.9f)
         .part ("Pluck", "latinws|PLUCK - Digital trap latino", "c..c..c...c..c..", K_PLUCK, 0, 0.5f, 0.15f, "BICX")
         .part ("Pad", I_PAD_ICE, "c---------------", K_PAD, 0, 0.35f, -0.15f, "ICX")
         .master (M_URB);
        add (b);
    }
    {
        B b ("Urbano", "Reggaeton atmosferico (productor 2020s)", 90, 50, 6, "iM7 bVIM7 bIIIM7 bVII", "Reggaeton");
        b.hint ("Texturas: pads anchos, piano con mucho espacio, dembow minimo, 808 limpio y delays a tempo.")
         .kit ("latin:1", DR_URB)
         .d ("kick", "x...x...x...x...").d ("rim", "...x..x....x..x.").d ("ch", "..x...x...x...x.").d ("shaker", "x.x.x.x.x.x.x.x.")
         .part ("808", I_SUB808, "x-------..x-x---", B_SUB, 0, 0.85f)
         .part ("Pad", "ws|Pad: Barrido (sweep)", "c---------------", K_PAD, 0, 0.45f, 0.0f, "BICX")
         .part ("Piano", I_PIANO_S, "a...a.....a...a.", K_DUB, 0, 0.45f, 0.2f, "BCX")
         .part ("Coro", "ws|Coro: Voces etereas", "h---------------", K_PAD, 0, 0.3f, -0.2f, "CX")
         .master (M_URB);
        add (b);
    }
    {
        B b ("Urbano", "Reggaeton nueva ola (dancehall-perreo)", 100, 50, 8, "i bVII bVI bVII", "Reggaeton");
        b.hint ("Mezcla de dancehall y perreo: bombo sincopado, bloques de madera, sub con glide y teclas de marimba.")
         .kit ("latin:7", DR_URB)
         .d ("kick", "x..x..x.x..x..x.").d ("rim", "...x..x....x..x.").d ("clap", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.")
         .d ("block", "..x.....x.x.....")
         .part ("Bajo", I_SUBREG, "x..x..x.x..x..x.", B_SUB, 0, 0.85f)
         .part ("Marimba", "latinws|PLUCK - Dembow marimba pluck", "a.a..a.a.a.a..a.", K_PLUCK, 0, 0.5f, 0.15f, "BICX")
         .master (M_URB);
        add (b);
    }
    {
        B b ("Urbano", "Dembow dominicano", 122, 50, 9, "i iv i v", "Dembow");
        b.hint ("Rapido y percusivo: bombo constante, caja y timbales a contratiempo, bajo 808 corto.")
         .kit ("latin:0", DR_URB)
         .d ("kick", "x...x...x...x...").d ("snare", "..x..x.x..x..x.x").d ("ch", "x.x.x.x.x.x.x.x.").d ("timbal", ".......x.......x").d ("guiro", "xxx.xxx.xxx.xxx.")
         .part ("Bajo", I_SUB808, "x.x...x.x.x...x.", B_SUB, 0, 0.85f)
         .part ("Sinte", "latinws|LEAD - Digital vocal", "c...c...c...c...", K_PLUCK, 0, 0.45f, 0.1f, "BIC")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Urbano", "Trap latino", 140, 50, 11, "i bVI iv V", "Trap");
        b.hint ("Medio tiempo a 140: 808 largo, charles con redobles, campanas oscuras.")
         .kit ("dm:dm808|808 trap (bombo largo)", DR_URB)
         .d ("kick", "x......x..x.....x.....x...x.....").d ("clap", "........x...............x.......").d ("ch", "x.x.x.x.x.xxx.x.x.x.x.x.xxxxxxxx")
         .d ("oh", "..............x.")
         .part ("808", I_SUB808, "x------.x-x.....x-----..x-x.....", B_SUB, 0, 0.9f)
         .part ("Campanas", "ws|Campanas: Caja de musica", "a...a...a.a.a...", K_PLUCK, 1, 0.4f, 0.15f, "BICX")
         .part ("Pad", I_PAD_ICE, "c---------------", K_PAD, 0, 0.35f, -0.15f, "ICX")
         .master (M_URB);
        add (b);
    }
    {
        B b ("Urbano", "Trap", 140, 50, 5, "i iv bVI V", "Trap");
        b.hint ("Trap clasico: 808 con distorsion, palmas en el 3, charles en semicorcheas y tresillos.")
         .kit ("dm:dm808|808 trap (bombo largo)", DR_URB)
         .d ("kick", "x.....x...x.......x.....x.......").d ("clap", "........x...............x.......").d ("ch", "x.x.x.x.xxx.x.x.x.x.x.x.x.xxxxxx")
         .part ("808", I_SUB808, "x-----x---x-------x-----x-------", B_SUB, 0, 0.9f)
         .part ("Melodia", "ws|Cuerdas: Pizzicato", "a..a..a.a..a..a.", K_PLUCK, 0, 0.45f, 0.15f, "BICX")
         .master (M_URB);
        add (b);
    }
    {
        B b ("Urbano", "Drill", 142, 50, 1, "i bVI bVII V", "Drill");
        b.hint ("Drill: bombos deslizados, caja en el 3 con fantasmas, 808 con glides.")
         .kit ("dm:dm808|808 trap (bombo largo)", DR_URB)
         .d ("kick", "x.....x...x.....x.x.......x.....").d ("snare", "........x.....o.........x..o....").d ("ch", "x..x..x.x..x..x.x..x..x.x.x.x.x.")
         .part ("808", I_SUB808, "x-----x-<.x-----x-x-------x-----", B_SUB, 0, 0.9f)
         .part ("Cuerdas", I_STR_SLOW, "c-------c-------", K_STR, 0, 0.4f, -0.1f, "BICX")
         .master (M_URB);
        add (b);
    }

    // =========================================================================================
    // HIP HOP
    {
        B b ("Hip hop", "Boom bap Nueva York 90s", 92, 58, 9, "i7 i7 iv7 v7", "Hip hop / Boom bap");
        b.hint ("Bombo y caja de sampler de 12 bits, swing de MPC, piano electrico y contrabajo.")
         .kit ("classic:4", DR_SP)
         .d ("kick", "x.....x...x.....x.....x..x.x....").d ("snare", "....x.......x.......x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("oh", "..............x.")
         .part ("Bajo", I_UPRIGHT, "x.....x...x.....x.....x..x......", B_TAPE, 0, 0.85f)
         .part ("Rhodes", I_EP, "c---....c--.....", K_EP, 0, 0.5f, 0.15f, "BICX")
         .part ("Cuerdas", I_STR_SLOW, "c---------------", K_STR, 0, 0.3f, -0.2f, "CX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Hip hop", "Raggamuffin hip hop 90s (Nueva York)", 95, 60, 7, "i i bVII i", "Hip hop / Boom bap");
        b.hint ("El cruce de rap y dancehall de los 90: bombo boom bap, aro de dancehall y bajo redondo.")
         .kit ("classic:5", DR_SP)
         .d ("kick", "x.....x.x.....x.").d ("snare", "....x.......x...").d ("rim", "...x..x....x..x.").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_DUBBASS, "x.....x.x..5..x.", B_DUB, 0, 0.85f)
         .part ("Organo", I_BUBBLE, "..c...c...c...c.", K_ORGAN, 0, 0.45f, 0.1f, "BICX")
         .part ("Metales", "ob8|METALES - Stab de metales 80s", "c.....c.........", BRASS, 0, 0.45f, -0.15f, "C")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Hip hop", "Hip hop Detroit 2000s", 90, 52, 4, "i bVI i bVII", "Hip hop / Boom bap");
        b.hint ("Duro y oscuro: bombo seco, caja con palmas, ostinato de piano menor y cuerdas tensas.")
         .kit ("dm:dm909|909 garage", DR_PUNCH)
         .d ("kick", "x.......x.x.....x......xx.x.....").d ("snare", "....x.......x...").d ("clap", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_BASS_E, "x.......x.x.....x......xx.x.....", B_ROUND, 0, 0.85f)
         .part ("Piano", I_PIANO, "a.a.a.a.a.a.a.a.", K_PIANO, 0, 0.5f, 0.1f, "BICX")
         .part ("Cuerdas", I_STR_STAC, "c...c...c...c.c.", K_STR, 0, 0.45f, -0.2f, "CX")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Hip hop", "G-funk costa oeste 90s", 94, 56, 6, "i7 iv7", "Hip hop / Boom bap");
        b.hint ("Funk lento: 808 con palmas, sinte silbido, bajo sinte gordo y piano electrico.")
         .kit ("dm:dm808|808 clasico", DR_PUNCH)
         .d ("kick", "x......x..x.....x.....x...x.....").d ("clap", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("tamb", "....x.......x...")
         .part ("Bajo", "ob8|BAJO - Bajo funk 2 polos", "x-....x.x..5..8.", B_ROUND, 0, 0.85f)
         .part ("Rhodes", I_EP80, "c--.....c--.....", K_EP, 0, 0.5f, 0.15f, "BICX")
         .part ("Silbido", "ob8|LEAD - Silbido", "8-------5-------", K_PLUCK, 1, 0.35f, -0.2f, "CX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Hip hop", "R&B 90s", 88, 58, 3, "IM7 iii7 vi7 IVM7", "R&B");
        b.hint ("R&B de los 90: swing marcado, rimshot, piano electrico y bajo sinte.")
         .kit ("dm:dm707|707 pop 80s", DR_PUNCH)
         .d ("kick", "x.....x...x..x..").d ("snare", "....x.......x...").d ("ch", "x.xxx.x.x.xxx.x.")
         .part ("Bajo", "ws|Bajo: Sinte redondo", "x.....x...x..5..", B_ROUND, 0, 0.85f)
         .part ("Rhodes", I_EP, "c---..c-----....", K_EP, 0, 0.5f, 0.1f, "BICX")
         .part ("Pad", I_PAD, "c---------------", K_PAD, 0, 0.3f, -0.15f, "CX")
         .master (M_SOFT);
        add (b);
    }
    {
        B b ("Hip hop", "Lo-fi", 80, 60, 2, "IIM7 iii7 vi7 V7", "Lo-fi");
        b.hint ("Lo-fi para estudiar: bateria saturada y filtrada, piano suave con acordes de septima.")
         .kit ("classic:4", DR_VINT)
         .d ("kick", "x......x..x.....").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_UPRIGHT, "x......x..x.....", B_TAPE, 0, 0.8f)
         .part ("Piano", I_PIANO_S, "c-----..c---....", "saturation:model=0,drive=6,tone=-0.5;" "reverb:room=55,wet=20", 0, 0.55f, 0.0f, "BICX")
         .master (M_TAPE);
        add (b);
    }

    // =========================================================================================
    // SALSA Y TROPICAL
    {
        B b ("Tropical", "Salsa clasica Nueva York 70s", 190, 50, 2, "i iv V7 i", "Salsa");
        b.hint ("Salsa dura: clave 2-3, cascara y campana, tumbao de conga, piano montuno, baby bass anticipado y metales.")
         .kit ("latin:3", DR_LATIN)
         .d ("clave", "....x...x...............x.....x.").d ("cascara", "x.x.xx.xx.x.x.xx.x.xx.xx.x.xx.x.").d ("cowbell", "x...x...x...x...")
         .d ("slap", "....x.......x...").d ("conga", "............x.x.").d ("tumba", "..............x.").d ("bongo", "x.x.x.x.x.x.x.x.").d ("guiro", "x..xx..xx..xx..x").d ("kick", "......x.....x...")
         .part ("Bajo", I_BABY, "......x-----5---", B_ROUND, 0, 0.85f)
         .part ("Piano", I_PIANO, "m.m.mm.mm.m.mm.m", K_PIANO, 0, 0.55f, 0.15f, "BICX")
         .part ("Metales", I_BRASS, "c.c...c.....c-..", BRASS, 0, 0.55f, -0.15f, "CX")
         .part ("Congas", P_CONGAS, "u.p.q.p.u.p.p.p.", PERC, 0, 0.5f, 0.25f, "BICX")
         .part ("Timbales", P_TIMBALES, "u.u.uu.uu.u.uu.u", PERC, 0, 0.45f, -0.25f, "BC")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Tropical", "Salsa big band boricua (metales al frente)", 196, 50, 7, "I IV V7 IV", "Salsa");
        b.hint ("Orquesta de baile con seccion de trompetas y trombones al frente, coro-pregon y montuno brillante.")
         .kit ("latin:3", DR_LATIN)
         .d ("clave", "....x...x...............x.....x.").d ("cowbell", "x...x...x...x...").d ("slap", "....x.......x...").d ("conga", "............x.x.")
         .d ("bongo", "x.x.x.x.x.x.x.x.").d ("guiro", "x..xx..xx..xx..x").d ("timbal", "..............................xx")
         .part ("Bajo", I_BABY, "......x-----5---", B_ROUND, 0, 0.85f)
         .part ("Piano", I_PIANO, "m.m.mm.mm.m.mm.m", K_PIANO, 0, 0.5f, 0.15f, "BICX")
         .part ("Trompetas", I_TRUMPET, "h.h...h.h...h-..", BRASS, 0, 0.55f, -0.2f, "CX")
         .part ("Trombones", I_BRASS, "c.c...c.c...c-..", BRASS, -1, 0.5f, 0.2f, "CX")
         .part ("Coro", I_CHOIR, "h-------........", K_PAD, 0, 0.35f, 0.0f, "C")
         .part ("Congas", P_CONGAS, "u.p.q.p.u.p.p.p.", PERC, 0, 0.5f, 0.25f, "BICX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Tropical", "Salsa romantica / sensual 90s", 184, 50, 0, "I vi IV V", "Salsa");
        b.hint ("Salsa de los 90 para bailar pegado: produccion limpia, piano brillante, cuerdas, metales suaves y bajo redondo.")
         .kit ("latin:4", DR_LATIN)
         .d ("clave", "....x...x...............x.....x.").d ("ride", "x.x.x.x.x.x.x.x.").d ("slap", "....x.......x...").d ("conga", "............x.x.")
         .d ("bongo", "x.x.x.x.x.x.x.x.").d ("guiro", "x..xx..xx..xx..x").d ("kick", "......x.....x...")
         .part ("Bajo", I_BABY, "......x-----5---", B_ROUND, 0, 0.85f)
         .part ("Piano", I_PIANO, "m.m.mm.mm.m.mm.m", K_PIANO, 0, 0.5f, 0.1f, "BICX")
         .part ("Cuerdas", I_STRINGS, "c---------------", K_STR, 0, 0.35f, -0.2f, "ICX")
         .part ("Metales", I_BRASS, "c.c...c.....c-..", BRASS, 0, 0.45f, 0.2f, "C")
         .part ("Congas", P_CONGAS, "u.p.q.p.u.p.p.p.", PERC, 0, 0.45f, 0.25f, "BC")
         .master (M_SOFT);
        add (b);
    }
    {
        B b ("Tropical", "Salsa moderna / timba", 200, 50, 9, "i iv bVII bIII", "Salsa");
        b.hint ("Timba: bombo, charles, campana de mambo, bajo con mas movimiento y piano con guajeos.")
         .kit ("latin:5", DR_LATIN)
         .d ("clave", "....x...x...............x.....x.").d ("kick", "x.....x...x...x.").d ("snare", "........x.......").d ("ch", "x.x.x.x.x.x.x.x.")
         .d ("cowbell", "x...x...x...x.x.").d ("slap", "....x.......x...").d ("conga", "..x.........x.x.").d ("chekere", "x.xxx.xxx.xxx.xx")
         .part ("Bajo", I_BASS_E, "x.....x.5...8.<.", B_ROUND, 0, 0.85f)
         .part ("Piano", I_PIANO, "a.a.aa.aa.a.aa.a", K_PIANO, 0, 0.5f, 0.15f, "BICX")
         .part ("Metales", I_BRASS, "c..c..c...c.c...", BRASS, 0, 0.5f, -0.2f, "CX")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Tropical", "Salsa con trombones (Nueva York 70s)", 186, 50, 7, "i iv V7 i", "Salsa");
        b.hint ("Salsa de barrio con dos trombones al frente, piano montuno, cuatro o tres y una percusion muy suelta.")
         .kit ("latin:3", DR_LATIN)
         .d ("clave", "....x...x...............x.....x.").d ("cascara", "x.x.xx.xx.x.x.xx.x.xx.xx.x.xx.x.").d ("cowbell", "x...x...x...x...")
         .d ("slap", "....x.......x...").d ("conga", "............x.x.").d ("bongo", "x.x.x.x.x.x.x.x.").d ("guiro", "x..xx..xx..xx..x")
         .part ("Bajo", I_BABY, "......x-----5---", B_ROUND, 0, 0.85f)
         .part ("Piano", I_PIANO, "m.m.mm.mm.m.mm.m", K_PIANO, 0, 0.5f, 0.15f, "BICX")
         .part ("Trombon 1", "vientos|Trombon;ws|Metales: Trompas suaves", "c.c...c.....c-..", BRASS, -1, 0.55f, -0.25f, "ICX")
         .part ("Trombon 2", "vientos|Trombon;ws|Metales: Trompas suaves", "t.t...t.....t-..", BRASS, -1, 0.45f, 0.25f, "CX")
         .part ("Cuatro", I_CUATRO, "a.a.a.a.a.a.a.a.", G_CLEAN, 1, 0.3f, 0.35f, "X")
         .part ("Congas", P_CONGAS, "u.p.q.p.u.p.p.p.", PERC, 0, 0.5f, 0.3f, "BICX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Tropical", "Salsa brava 80s", 192, 50, 9, "i iv bVII bIII", "Salsa");
        b.hint ("Salsa de los 80 con fuerza de barrio: metales potentes, mambos largos y timbales protagonistas.")
         .kit ("latin:3", DR_LATIN)
         .d ("clave", "....x...x...............x.....x.").d ("cowbell", "x...x...x...x...").d ("slap", "....x.......x...").d ("conga", "............x.x.")
         .d ("bongo", "x.x.x.x.x.x.x.x.").d ("timbal", "..............x...............xx").d ("guiro", "x..xx..xx..xx..x")
         .part ("Bajo", I_BABY, "......x-----5---", B_ROUND, 0, 0.85f)
         .part ("Piano", I_PIANO, "m.m.mm.mm.m.mm.m", K_PIANO, 0, 0.5f, 0.15f, "BICX")
         .part ("Trompetas", I_TRUMPET, "h.h.h...h.h.....", BRASS, 0, 0.5f, -0.2f, "CX")
         .part ("Trombones", I_BRASS, "c.c.c...c.c.....", BRASS, -1, 0.45f, 0.2f, "CX")
         .part ("Timbales", P_TIMBALES, "u.u.uu.uu.u.uu.u", PERC, 0, 0.45f, -0.3f, "BCX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Tropical", "Salsa jibara / gorda 90s", 190, 50, 2, "I IV V7 I", "Salsa");
        b.hint ("Salsa bailable de los 90 con sabor jibaro: cuatro en los interludios, piano, metales y coros de pueblo.")
         .kit ("latin:4", DR_LATIN)
         .d ("clave", "....x...x...............x.....x.").d ("cowbell", "x...x...x...x...").d ("slap", "....x.......x...").d ("conga", "............x.x.")
         .d ("bongo", "x.x.x.x.x.x.x.x.").d ("guiro", "x..xx..xx..xx..x").d ("kick", "......x.....x...")
         .part ("Bajo", I_BABY, "......x-----5---", B_ROUND, 0, 0.85f)
         .part ("Piano", I_PIANO, "m.m.mm.mm.m.mm.m", K_PIANO, 0, 0.5f, 0.1f, "BICX")
         .part ("Cuatro", I_CUATRO, "a.a.a.a.a.a.a.a.", G_CLEAN, 1, 0.45f, 0.3f, "IX")
         .part ("Metales", I_BRASS, "c.c...c.....c-..", BRASS, 0, 0.5f, -0.2f, "CX")
         .part ("Coro", I_CHOIR, "h-------........", K_PAD, 0, 0.3f, 0.0f, "C")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Tropical", "Salsa romantica moderna (2000s)", 188, 50, 4, "vi IV I V", "Salsa");
        b.hint ("Salsa de gran produccion: cuerdas, metales brillantes, piano limpio y bajo muy definido.")
         .kit ("latin:4", DR_LATIN)
         .d ("clave", "....x...x...............x.....x.").d ("ride", "x.x.x.x.x.x.x.x.").d ("slap", "....x.......x...").d ("conga", "............x.x.")
         .d ("bongo", "x.x.x.x.x.x.x.x.").d ("guiro", "x..xx..xx..xx..x").d ("kick", "......x.....x...")
         .part ("Bajo", I_BABY, "......x-----5---", B_ROUND, 0, 0.85f)
         .part ("Piano", I_PIANO, "m.m.mm.mm.m.mm.m", K_PIANO, 0, 0.5f, 0.1f, "BICX")
         .part ("Cuerdas", I_STRINGS, "c---------------", K_STR, 0, 0.4f, -0.25f, "ICX")
         .part ("Metales", I_BRASS, "h.h...h.....h-..", BRASS, 0, 0.5f, 0.25f, "CX")
         .part ("Congas", P_CONGAS, "u.p.q.p.u.p.p.p.", PERC, 0, 0.45f, 0.3f, "BC")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Tropical", "Mambo / son de big band (Cuba 50s)", 176, 50, 10, "I vi ii V7", "Salsa");
        b.hint ("Big band tropical de los 50: saxos y trompetas en mambo, piano, contrabajo y percusion de orquesta.")
         .kit ("latin:5", DR_LATIN)
         .d ("clave", "....x...x...............x.....x.").d ("cowbell", "x...x...x...x...").d ("conga", "....x.......x.x.").d ("bongo", "x.x.x.x.x.x.x.x.").d ("maracas", "x.x.x.x.x.x.x.x.")
         .part ("Contrabajo", I_UPRIGHT, "......x-----5---", B_ROUND, 0, 0.8f)
         .part ("Piano", I_PIANO, "m.m.mm.mm.m.mm.m", K_PIANO, 0, 0.45f, 0.1f, "BICX")
         .part ("Saxos", I_SAX, "c.c.c...c-..c...", BRASS, -1, 0.5f, -0.25f, "BCX")
         .part ("Trompetas", I_TRUMPET, "h...h.h.....h---", BRASS, 0, 0.5f, 0.25f, "CX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Tropical", "Bomba y plena con combo (50s-60s)", 132, 50, 7, "I I V7 I", "Plena");
        b.hint ("El combo que llevo la bomba y la plena al baile: barriles y panderos con piano, saxos, trompeta y coro.")
         .kit ("latin:3", DR_LATIN)
         .d ("timbalL", "x.......x.......").d ("timbal", "..x.x...x.x.x...").d ("guiro", "x.xxx.xxx.xxx.xx").d ("cascara", "x.xx.x.xx.xx.x.x")
         .part ("Bajo", I_UPRIGHT, "x...5...x...5...", B_ROUND, 0, 0.8f)
         .part ("Piano", I_PIANO, "x.c.5.c.x.c.5.c.", K_PIANO, 0, 0.45f, 0.15f, "BICX")
         .part ("Saxos", I_SAX, "c.c.c...c.c.c...", BRASS, 0, 0.45f, -0.25f, "CX")
         .part ("Trompeta", I_TRUMPET, "h---....h.h.....", BRASS, 0, 0.4f, 0.25f, "C")
         .part ("Panderos", P_PANDEROS, "p.q.p.u.p.q.p.uu", PERC, 0, 0.5f, -0.1f, "BICX")
         .part ("Barriles", P_BARRILES, "p..q..p.p..q..u.", PERC, 0, 0.45f, 0.1f, "BC")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Pop", "Balada romantica orquestal 70s-80s", 74, 52, 2, "IM7 vi7 ii7 V7", "Balada");
        b.hint ("La gran balada latina de orquesta: cuerdas, piano, bajo, bateria suave y metales al final.")
         .kit ("acoustic:4", DR_ROOM)
         .d ("kick", "x.......x.......").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_BASS_E, "x-------5---x---", B_ROUND, 0, 0.75f)
         .part ("Piano", I_PIANO, "a.a.a.a.a.a.a.a.", K_PIANO, 0, 0.5f, 0.1f, "BICX")
         .part ("Cuerdas", I_STR_SLOW, "c---------------", K_STR, 0, 0.45f, -0.15f, "ICX")
         .part ("Metales", "vientos|Trompas;ws|Metales: Trompas suaves", "c-------c-------", BRASS, 0, 0.35f, 0.25f, "C")
         .master (M_SOFT);
        add (b);
    }
    {
        B b ("Pop", "Balada con guitarra acustica (cantautor)", 78, 54, 4, "I vi ii V7", "Balada");
        b.hint ("Guitarra acustica virtuosa al frente (punteo y rasgueo), bongo suave, bajo y cuerdas.")
         .kit ("latin:4", DR_LATIN)
         .d ("bongo", "x...x.x.x...x.x.").d ("maracas", "x.x.x.x.x.x.x.x.")
         .part ("Guitarra", I_NYLON, "a.a.a.a.a.a.a.a.", G_CLEAN, 0, 0.55f, 0.0f, "BICX")
         .part ("Bajo", I_UPRIGHT, "x.......5.......", B_ROUND, 0, 0.7f, 0.0f, "BCX")
         .part ("Cuerdas", I_STR_SLOW, "c---------------", K_STR, 0, 0.3f, 0.0f, "CX")
         .master (M_SOFT);
        add (b);
    }
    {
        B b ("Reggae", "Reggae en espanol bailable (Panama 90s)", 100, 52, 9, "i i bVII bVI", "Dancehall");
        b.hint ("El reggae en espanol de discoteca de los 90: riddim digital, sinte brillante y bajo de sinte saltarin.")
         .kit ("latin:8", DR_REGGAE)
         .d ("kick", "x..x..x.x..x..x.").d ("rim", "...x..x....x..x.").d ("ch", "x.x.x.x.x.x.x.x.").d ("block", "..x.....x.x.....")
         .part ("Bajo", I_DHBASS, "x..x..x.x..x..x.", B_DUB, 0, 0.85f)
         .part ("Sinte", "ob8|POLY - Teclas brillantes", "c..c..c...c..c..", K_SKANK, 0, 0.45f, 0.15f, "BICX")
         .part ("Lead", "latinws|LEAD - Silbido dancehall", "8---5---7---5---", K_PLUCK, 1, 0.3f, -0.2f, "C")
         .master (M_URB);
        add (b);
    }
    {
        B b ("Tropical", "Merengue", 150, 50, 7, "I I V7 V7 I I V7 I", "Merengue");
        b.hint ("Tambora, guira en semicorcheas, bajo de negras alternando fundamental y quinta, acordeon y saxos.")
         .kit ("latin:3", DR_LATIN)
         .d ("kick", "x...x...x...x...").d ("guiro", "x.xxx.xxx.xxx.xx").d ("timbal", "...x..x....x..x.").d ("timbalL", "x.......x.......").d ("cowbell", "x...x...x...x...")
         .part ("Bajo", I_BASS_E, "x...5...x...5...", B_ROUND, 0, 0.85f)
         .part ("Acordeon", I_ACCORDION, "a.a.a.a.a.a.a.a.", K_ORGAN, 0, 0.5f, 0.15f, "BICX")
         .part ("Saxos", I_SAX, "c.c.c...c.c.c...", BRASS, 0, 0.45f, -0.2f, "CX")
         .part ("Piano", I_PIANO, "..c...c...c...c.", K_PIANO, 0, 0.4f, 0.1f, "BC")
         .part ("Tambora", P_TAMBORA, "p..q..u.p..q.pq.", PERC, 0, 0.55f, -0.1f, "BICX")
         .part ("Guira", P_GUIRA, "p.qqp.qqp.qqp.qq", PERC, 0, 0.45f, 0.3f, "BICX")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Tropical", "Bachata", 128, 50, 9, "i iv V7 i", "Bachata");
        b.hint ("Requinto arpegiando, segunda guitarra, bajo sincopado, bongo (martillo) y guira.")
         .kit ("latin:4", DR_LATIN)
         .d ("bongo", "x.xxx.xxx.xxx.xx").d ("bongoL", "......x.......x.").d ("guiro", "x.xxx.xxx.xxx.xx").d ("kick", "x.......x.......")
         .part ("Bajo", I_BASS_E, "x...5..x8...5...", B_ROUND, 0, 0.85f)
         .part ("Requinto", I_REQUINTO, "a.a.a.a.a.a.a.a.", G_CLEAN, 1, 0.5f, 0.15f, "BICX")
         .part ("Guitarra ritmica", I_NYLON, "..c...c...c...c.", G_CLEAN, 0, 0.4f, -0.2f, "BCX")
         .part ("Bongo", P_BONGOS, "p.qqp.qqp.qqp.qq", PERC, 0, 0.45f, 0.2f, "BICX")
         .part ("Guira", P_GUIRA, "p.qqp.qqp.qqp.qq", PERC, 0, 0.4f, -0.3f, "BC")
         .master (M_SOFT);
        add (b);
    }
    {
        B b ("Tropical", "Bolero", 82, 54, 2, "IM7 vi7 ii7 V7", "Balada");
        b.hint ("Bolero: maracas, bongo suave, requinto y guitarra, contrabajo en 1 y 3.")
         .kit ("latin:4", DR_LATIN)
         .d ("maracas", "x.xxx.xxx.xxx.xx").d ("bongo", "x...x.x.x...x.x.").d ("clave", "x..x..x...x.x...")
         .part ("Contrabajo", I_UPRIGHT, "x.......5.......", B_ROUND, 0, 0.8f)
         .part ("Requinto", I_REQUINTO, "a...a.a.a...a.a.", G_CLEAN, 1, 0.45f, 0.15f, "BICX")
         .part ("Guitarra", I_NYLON, "c...c.c.c...c.c.", G_CLEAN, 0, 0.4f, -0.15f, "BICX")
         .part ("Cuerdas", I_STR_SLOW, "c---------------", K_STR, 0, 0.3f, 0.0f, "CX")
         .master (M_SOFT);
        add (b);
    }
    {
        B b ("Tropical", "Cumbia", 96, 50, 2, "I V7 V7 I", "Cumbia");
        b.hint ("Guacharaca, tambora y conga, bajo en 1 y 3 con la quinta, acordeon.")
         .kit ("latin:3", DR_LATIN)
         .d ("guiro", "x.xxx.xxx.xxx.xx").d ("kick", "x.......x.......").d ("conga", "..x...x...x...x.").d ("timbal", "....x.......x...")
         .part ("Bajo", I_BASS_E, "x...5...x...5...", B_ROUND, 0, 0.85f)
         .part ("Acordeon", I_ACCORDION, "..c...c...c...c.", K_ORGAN, 0, 0.5f, 0.15f, "BICX")
         .part ("Guacharaca", P_GUIRO, "p.qqp.qqp.qqp.qq", PERC, 0, 0.45f, 0.3f, "BICX")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Tropical", "Plena puertorriquena", 116, 50, 5, "I I V7 I", "Plena");
        b.hint ("Panderos (seguidor, punteador y requinto), guiro, cuatro y bajo.")
         .kit ("latin:3", DR_LATIN)
         .d ("timbalL", "x.......x.......").d ("timbal", "..x.x...x.x.x...").d ("guiro", "x.xxx.xxx.xxx.xx")
         .part ("Bajo", I_BASS_E, "x...5...x...5...", B_ROUND, 0, 0.8f)
         .part ("Cuatro", I_CUATRO, "a.a.a.a.c...c...", G_CLEAN, 1, 0.5f, 0.15f, "BICX")
         .part ("Panderos", P_PANDEROS, "p.q.p.u.p.q.p.uu", PERC, 0, 0.55f, -0.15f, "BICX")
         .part ("Trompeta", I_TRUMPET, "h.h.h...........", BRASS, 0, 0.4f, -0.25f, "C")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Tropical", "Bomba (sica)", 118, 50, 9, "i V7 V7 i", "Bomba");
        b.hint ("Barriles (buleador y subidor), cua (palitos) y maraca; coro-respuesta.")
         .kit ("latin:3", DR_LATIN)
         .d ("cascara", "x.xx.x.xx.xx.x.x").d ("tumba", "x..x..x.x..x..x.").d ("maracas", "x.x.x.x.x.x.x.x.")
         .part ("Barriles", P_BARRILES, "p..q..p.p..q..u.", PERC, 0, 0.6f, -0.1f, "BICX")
         .part ("Bajo", I_BASS_E, "x..x..5.x..x..5.", B_ROUND, 0, 0.75f)
         .part ("Coro", I_CHOIR, "h-------........", K_PAD, 0, 0.35f, 0.0f, "C")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Tropical", "Decima / seis puertorriqueno (musica jibara)", 120, 50, 4, "I I IV V7 V7 V7 I I", "Decima / Seis");
        b.hint ("Cuatro puntea, guitarra acompana, bongo y guiro: forma de seis con interludios del cuatro entre decimas.")
         .kit ("latin:3", DR_LATIN)
         .d ("bongo", "x.x.x.xxx.x.x.xx").d ("guiro", "x.xxx.xxx.xxx.xx").d ("clave", "x...x...x...x...")
         .part ("Cuatro", I_CUATRO, "a.a.a.a.a.a.a.a.", G_CLEAN, 1, 0.55f, 0.15f, "BICX")
         .part ("Guitarra", I_NYLON, "x.c.5.c.x.c.5.c.", G_CLEAN, 0, 0.45f, -0.15f, "BICX")
         .part ("Bajo", I_BASS_E, "x...5...x...5...", B_ROUND, 0, 0.7f, 0.0f, "BC")
         .part ("Guiro", P_GUIRO, "p.qqp.qqp.qqp.qq", PERC, 0, 0.4f, 0.3f, "BICX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Tropical", "Son cubano", 104, 50, 9, "i iv V7 i", "Salsa");
        b.hint ("Tres, bongo, maracas, clave 2-3 y bajo anticipado.")
         .kit ("latin:5", DR_LATIN)
         .d ("clave", "....x...x...............x.....x.").d ("bongo", "x.x.x.x.x.x.x.x.").d ("maracas", "x.x.x.x.x.x.x.x.").d ("conga", "..........x.x...")
         .part ("Bajo", I_BABY, "......x-----5---", B_ROUND, 0, 0.8f)
         .part ("Tres", I_TRES, "m.m.mm.mm.m.mm.m", G_CLEAN, 0, 0.5f, 0.15f, "BICX")
         .part ("Trompeta", I_TRUMPET, "h.....h.....h...", BRASS, 0, 0.4f, -0.2f, "C")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Tropical", "Tango", 120, 50, 2, "i iv V7 i", "Tango");
        b.hint ("Sin bateria: marcato en cuatro del contrabajo y el piano, bandoneon y violines.")
         .part ("Contrabajo", I_UPRIGHT, "x...x...x...5...", B_ROUND, 0, 0.8f)
         .part ("Piano", I_PIANO, "w...c...w...c.c.", K_PIANO, 0, 0.5f, 0.1f, "BICX")
         .part ("Bandoneon", I_BANDONEON, "c-.c-.c.c-.c-.c.", K_ORGAN, 0, 0.5f, -0.15f, "BICX")
         .part ("Violines", I_STRINGS, "h---h---h-------", K_STR, 0, 0.4f, 0.2f, "CX")
         .master (M_SOFT);
        add (b);
    }
    {
        B b ("Tropical", "Soca", 158, 50, 0, "I V vi IV", "EDM / House");
        b.hint ("Bombo en negras, hierro (iron) en corcheas, bajo sinte a contratiempo y metales.")
         .kit ("latin:9", DR_URB)
         .d ("kick", "x...x...x...x...").d ("snare", "....x.......x...").d ("iron", "x.xxx.xxx.xxx.xx").d ("ch", "..x...x...x...x.")
         .part ("Bajo", "ob8|BAJO - Bajo OB 4 polos", "..x...x...x..xx.", B_ROUND, 0, 0.85f)
         .part ("Metales", "ob8|METALES - Brass OB grueso", "c..c..c.........", BRASS, 0, 0.5f, 0.15f, "CX")
         .part ("Sinte", "ws|Synth: Stab de house", "..c...c...c...c.", K_PLUCK, 0, 0.4f, -0.15f, "BIC")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Tropical", "Afrobeats", 104, 54, 7, "IM7 vi7 ii7 V", "Afrobeats");
        b.hint ("Patron de tumbadora y shaker, bombo sincopado, guitarra limpia y piano log drum.")
         .kit ("latin:10", DR_URB)
         .d ("kick", "x.....x...x.....").d ("rim", "...x..x...x..x..").d ("shaker", "x.xxx.xxx.xxx.xx").d ("conga", "..x...x.x.x...x.")
         .part ("Bajo", "bass303|Bajo house redondo", "x.....x.<.x.....", B_ROUND, 0, 0.85f)
         .part ("Guitarra", I_GTR_CLEAN, "..a...a...a...a.", G_CLEAN, 1, 0.45f, 0.2f, "BICX")
         .part ("Piano", I_EP, "c..c..c.........", K_EP, 0, 0.45f, -0.15f, "BCX")
         .part ("Djembe", P_DJEMBE, "p..q..u.p.q.u...", PERC, 0, 0.4f, 0.25f, "BC")
         .master (M_URB);
        add (b);
    }

    // =========================================================================================
    // REGGAE Y DANCEHALL
    {
        B b ("Reggae", "Reggae roots one drop (Jamaica 70s)", 74, 62, 9, "i iv i v", "Reggae");
        b.hint ("One drop: bombo y cross-stick solo en el 3, skank en 2 y 4, bubble de organo y bajo melodico.")
         .kit ("latin:11", DR_REGGAE)
         .d ("kick", "........x.......").d ("rim", "........x.......").d ("ch", "x.x.x.x.x.x.x.x.").d ("oh", "..............x.")
         .part ("Bajo", I_DUBBASS, "x--..5..8-..7.5.", B_DUB, 0, 0.9f)
         .part ("Skank", I_SKANK, "....c.......c...", K_SKANK, 0, 0.5f, 0.2f, "BICX")
         .part ("Organo bubble", I_BUBBLE, "..c.c...c.c.c.c.", K_ORGAN, 0, 0.4f, -0.2f, "BCX")
         .part ("Guitarra", I_GTR_CLEAN, "....c.......c...", G_CLEAN, 0, 0.4f, -0.3f, "BC")
         .part ("Metales", I_BRASS_SKA, "h-------h---....", BRASS, 0, 0.35f, 0.3f, "C")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Reggae", "Roots espiritual (nyabinghi)", 72, 64, 2, "i i iv i", "Reggae");
        b.hint ("Roots meditativo: tambores nyabinghi, one drop suave, bajo profundo y armonias.")
         .kit ("latin:11", DR_REGGAE)
         .d ("kick", "........x.......").d ("rim", "........x.......").d ("conga", "x.......x...x...").d ("shaker", "x.x.x.x.x.x.x.x.").d ("ch", "x...x...x...x...")
         .part ("Bajo", I_DUBBASS, "x--..x..5-..x...", B_DUB, 0, 0.9f)
         .part ("Skank", I_SKANK, "....c.......c...", K_SKANK, 0, 0.45f, 0.2f, "BICX")
         .part ("Organo bubble", I_BUBBLE, "..c.c...c.c.c.c.", K_ORGAN, 0, 0.4f, -0.2f, "BCX")
         .part ("Coro", I_CHOIR, "c---------------", K_PAD, 0, 0.3f, 0.0f, "C")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Reggae", "Reggae steppers / dub", 76, 58, 7, "i i bVII i", "Reggae");
        b.hint ("Steppers: bombo en las cuatro negras, caja en el 3, bajo hipnotico y ecos de dub.")
         .kit ("latin:12", DR_DUB)
         .d ("kick", "x...x...x...x...").d ("snare", "........x.......").d ("ch", "..x...x...x...x.").d ("oh", "x.......x.......")
         .part ("Bajo", I_DUBBASS, "x.x...5.x.x...7.", B_DUB, 0, 0.9f)
         .part ("Skank", I_SKANK, "....c.......c...", K_DUB, 0, 0.45f, 0.2f, "BICX")
         .part ("Melodica", "latinws|LEAD - Flauta de pan", "8---5---3---1---", K_DUB, 1, 0.35f, -0.2f, "CX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Reggae", "Lovers rock / reggae romantico", 78, 60, 3, "IM7 vi7 ii7 V7", "Reggae");
        b.hint ("Reggae suave y romantico: rockers, piano electrico, bajo redondo y armonias de soul.")
         .kit ("latin:13", DR_REGGAE)
         .d ("kick", "x.......x.......").d ("rim", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_DUBBASS, "x...5.x.x-..3.5.", B_DUB, 0, 0.85f)
         .part ("Skank", I_SKANK, "....c.......c...", K_SKANK, 0, 0.45f, 0.2f, "BICX")
         .part ("Rhodes", I_EP, "..c...c...c...c.", K_EP, 0, 0.4f, -0.2f, "BCX")
         .part ("Cuerdas", I_STRINGS, "c---------------", K_STR, 0, 0.3f, 0.0f, "C")
         .master (M_SOFT);
        add (b);
    }
    {
        B b ("Reggae", "Reggae pop britanico 80s", 88, 56, 0, "I vi IV V", "Pop");
        b.hint ("Reggae de banda grande de los 80: rockers, metales, organo, sinte y bajo pegadizo.")
         .kit ("latin:13", DR_REGGAE)
         .d ("kick", "x.......x.......").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("tamb", "..x...x...x...x.")
         .part ("Bajo", I_BASS_E, "x..5..x.x...5.8.", B_ROUND, 0, 0.85f)
         .part ("Skank", I_SKANK, "....c.......c...", K_SKANK, 0, 0.45f, 0.2f, "BICX")
         .part ("Organo", I_BUBBLE, "..c.c...c.c.c.c.", K_ORGAN, 0, 0.35f, -0.2f, "BCX")
         .part ("Metales", I_BRASS_SKA, "h...h...h.h.h...", BRASS, 0, 0.45f, 0.3f, "CX")
         .part ("Sinte", "ws|Metales: Synth brass 80s", "c---------------", K_PAD, 0, 0.3f, -0.3f, "C")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Reggae", "Reggae pop crossover 90s", 92, 56, 7, "I IV V IV", "Pop");
        b.hint ("Reggae radial de los 90: steppers suave, piano, guitarra skank y coros.")
         .kit ("latin:12", DR_REGGAE)
         .d ("kick", "x...x...x...x...").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("shaker", "x.xxx.xxx.xxx.xx")
         .part ("Bajo", I_BASS_E, "x..x..5.x...8.5.", B_ROUND, 0, 0.85f)
         .part ("Skank", I_SKANK, "....c.......c...", K_SKANK, 0, 0.45f, 0.2f, "BICX")
         .part ("Piano", I_PIANO, "..c...c...c...c.", K_PIANO, 0, 0.4f, -0.2f, "BCX")
         .part ("Coro", I_CHOIR, "c-------c-------", K_PAD, 0, 0.3f, 0.0f, "C")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Reggae", "Reggae en espanol (roots latino)", 78, 60, 4, "I IV V IV", "Reggae");
        b.hint ("Reggae de banda latinoamericana: one drop, guitarra skank, organo, bajo melodico y metales.")
         .kit ("latin:11", DR_REGGAE)
         .d ("kick", "........x.......").d ("rim", "........x.......").d ("ch", "x.x.x.x.x.x.x.x.").d ("oh", "..............x.")
         .part ("Bajo", I_DUBBASS, "x..5..8.x-..5.3.", B_DUB, 0, 0.9f)
         .part ("Guitarra skank", I_GTR_CLEAN, "....c.......c...", K_SKANK, 0, 0.45f, 0.25f, "BICX")
         .part ("Organo bubble", I_BUBBLE, "..c.c...c.c.c.c.", K_ORGAN, 0, 0.35f, -0.25f, "BCX")
         .part ("Metales", I_BRASS_SKA, "h---h---h.h.h---", BRASS, 0, 0.4f, 0.1f, "C")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Reggae", "Reggae en espanol rioplatense (roots-rock)", 84, 58, 9, "i bVII bVI bVII", "Reggae");
        b.hint ("Reggae con raiz rockera: rockers, bajo grave y guitarra limpia con delay.")
         .kit ("latin:13", DR_REGGAE)
         .d ("kick", "x.......x.......").d ("rim", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_DUBBASS, "x...5.x.x...8.7.", B_DUB, 0, 0.9f)
         .part ("Guitarra skank", I_GTR_CLEAN, "....c.......c...", K_SKANK, 0, 0.45f, 0.25f, "BICX")
         .part ("Organo", I_BUBBLE, "..c.c...c.c.c.c.", K_ORGAN, 0, 0.35f, -0.25f, "BCX")
         .part ("Guitarra solista", I_GTR_CRUNCH, "8---5---3-5-8---", G_CRUNCH, 1, 0.35f, -0.1f, "CX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Reggae", "Raggamuffin en espanol (Panama 80s-90s)", 98, 54, 9, "i i iv v", "Dancehall");
        b.hint ("La raiz panamena: riddim de dancehall digital, aro adelantado (pre-dembow) y bajo de sinte.")
         .kit ("latin:8", DR_REGGAE)
         .d ("kick", "x.....x.x.....x.").d ("rim", "...x..x....x..x.").d ("ch", "x.x.x.x.x.x.x.x.").d ("block", "..x.......x.....")
         .part ("Bajo", I_DHBASS, "x..x..x.x..x..5.", B_DUB, 0, 0.85f)
         .part ("Teclas", I_SKANK, "..c...c...c...c.", K_SKANK, 0, 0.45f, 0.15f, "BICX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Reggae", "Dancehall raggamuffin 90s", 94, 54, 2, "i i bVII bVI", "Dancehall");
        b.hint ("Riddim digital de los 90 para voces graves y fuertes: bombo 3-3-2, caja seca y bajo de sinte pesado.")
         .kit ("latin:6", DR_REGGAE)
         .d ("kick", "x..x..x.x..x..x.").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("block", "..x.....x.x.....")
         .part ("Bajo", I_DHBASS, "x..x..x.x..x..x.", B_DUB, 0, 0.9f)
         .part ("Teclas", "ob8|POLY - Acordes OB (estilo 80s)", "..c...c...c...c.", K_SKANK, 0, 0.4f, 0.15f, "BICX")
         .part ("Sirena", "ob8|EFECTO - Sirena S&H", "c---------------", K_DUB, 0, 0.2f, -0.2f, "I")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Reggae", "Dancehall voz ronca (riddim pesado)", 90, 52, 5, "i i i bVII", "Dancehall");
        b.hint ("Riddim minimo y oscuro: bombo y caja muy secos, golpes de tom y bajo sub con sierra.")
         .kit ("latin:6", DR_REGGAE)
         .d ("kick", "x.....x...x.....").d ("snare2", "....x.......x...").d ("rim", "...x..x....x..x.").d ("tomL", "..............x.").d ("ch", "x...x...x...x...")
         .part ("Bajo", I_DHBASS, "x.....x...x...7.", B_DUB, 0, 0.9f)
         .part ("Stab", "ob8|METALES - Stab de metales 80s", "c.........c.....", K_DUB, 0, 0.35f, 0.2f, "BCX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Reggae", "Dancehall pop / reggae fusion 90s", 96, 56, 0, "I V vi IV", "Dancehall");
        b.hint ("Dancehall de radio de los 90: estribillos cantados, guitarra limpia, organo y bajo pegadizo.")
         .kit ("latin:6", DR_REGGAE)
         .d ("kick", "x..x..x.x..x..x.").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("shaker", "x.xxx.xxx.xxx.xx")
         .part ("Bajo", I_BASS_E, "x..x..5.x..x..8.", B_ROUND, 0, 0.85f)
         .part ("Guitarra", I_GTR_CLEAN, "..c...c...c...c.", G_CLEAN, 0, 0.4f, 0.25f, "BICX")
         .part ("Organo", I_BUBBLE, "....c.......c...", K_ORGAN, 0, 0.35f, -0.2f, "BCX")
         .part ("Coro", I_CHOIR, "c-------c-------", K_PAD, 0, 0.3f, 0.0f, "C")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Reggae", "Dancehall moderno", 102, 50, 1, "i bVI bVII i", "Dancehall");
        b.hint ("Dancehall actual: bombo pesado, palmas dobles, sub 808 y pluck digital.")
         .kit ("latin:7", DR_URB)
         .d ("kick", "x..x..x.x..x..x.").d ("clap", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("block", "..x.....x.x.....")
         .part ("808", I_SUBREG, "x..x..x.x..x..x.", B_SUB, 0, 0.9f)
         .part ("Pluck", "latinws|PLUCK - Kalimba", "a..a..a.a..a..a.", K_PLUCK, 0, 0.45f, 0.15f, "BICX")
         .master (M_URB);
        add (b);
    }

    // =========================================================================================
    // SKA
    {
        B b ("Ska", "Ska jamaicano (primera ola)", 120, 58, 7, "I vi IV V", "Ska");
        b.hint ("Guitarra y piano a contratiempo, bajo caminando en negras, metales al unisono.")
         .kit ("acoustic:2", DR_ROOM)
         .d ("kick", "x.......x.......").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("ride", "..x...x...x...x.")
         .part ("Bajo", I_UPRIGHT, "x...3...5...<...", B_ROUND, 0, 0.85f)
         .part ("Guitarra", I_GTR_CLEAN, "..c...c...c...c.", K_SKANK, 0, 0.45f, 0.25f, "BICX")
         .part ("Piano", I_PIANO, "..c...c...c...c.", K_PIANO, 0, 0.4f, -0.25f, "BCX")
         .part ("Metales", I_BRASS_SKA, "h---h.h.h---....", BRASS, 0, 0.5f, 0.0f, "CX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Ska", "Ska latino festivo (rioplatense)", 178, 50, 2, "i iv V7 i", "Ska");
        b.hint ("Ska de fiesta de banda latina: bateria acelerada, contratiempos, metales al frente y aire de murga.")
         .kit ("acoustic:2", DR_ROOM)
         .d ("kick", "x.......x.......").d ("snare", "....x.......x...").d ("ch", "..x...x...x...x.").d ("crash", "x...............................")
         .d ("tomH", "..............................xx")
         .part ("Bajo", I_BASS_PICK, "x...5...8...5...", B_ROCK, 0, 0.85f)
         .part ("Guitarra", I_GTR_CRUNCH, "..c...c...c...c.", G_CRUNCH, 0, 0.45f, 0.25f, "BICX")
         .part ("Organo", I_ORGAN, "..c...c...c...c.", K_ORGAN, 0, 0.35f, -0.25f, "BC")
         .part ("Metales", I_BRASS_SKA, "h.h.h...h---h...", BRASS, 0, 0.55f, 0.0f, "CX")
         .part ("Percusion", P_TIMBALES, "..........p.q.pp", PERC, 0, 0.35f, 0.3f, "C")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Ska", "Cuarteto-rock / ska argentino", 150, 50, 7, "I V vi IV", "Ska");
        b.hint ("Rock de barrio con aire de cuarteto y ska: piano tumbao, acordeon, guitarra y coros de cancha.")
         .kit ("acoustic:2", DR_ROOM)
         .d ("kick", "x.....x.x.......").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("tamb", "..x...x...x...x.")
         .part ("Bajo", I_BASS_PICK, "x..5..x.x..5..8.", B_ROCK, 0, 0.85f)
         .part ("Piano", I_PIANO, "x.c.5.c.x.c.5.c.", K_PIANO, 0, 0.45f, 0.15f, "BICX")
         .part ("Acordeon", I_ACCORDION, "c---c---c-c-c---", K_ORGAN, 0, 0.4f, -0.2f, "CX")
         .part ("Guitarra", I_GTR_CRUNCH, "..c...c...c...c.", G_CRUNCH, 0, 0.4f, 0.3f, "BC")
         .part ("Coro", I_CHOIR, "h-------h-------", K_PAD, 0, 0.3f, 0.0f, "C")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Ska", "Ska pop 90s (tercera ola)", 160, 50, 9, "I V vi IV", "Ska");
        b.hint ("Ska pop de los 90: contratiempos de guitarra, metales, bajo mas rockero y estribillos pop.")
         .kit ("acoustic:2", DR_ROCK)
         .d ("kick", "x.......x.x.....").d ("snare", "....x.......x...").d ("ch", "..x...x...x...x.").d ("oh", "..............x.")
         .part ("Bajo", I_BASS_PICK, "x.x.5.5.x.x.8.5.", B_ROCK, 0, 0.85f)
         .part ("Guitarra", I_GTR_CLEAN, "..c...c...c...c.", K_SKANK, 0, 0.45f, 0.25f, "BIX")
         .part ("Guitarra coro", I_GTR_DIST, "r-r-r-r-r-r-r-r-", G_DIST, 0, 0.45f, -0.25f, "C")
         .part ("Metales", I_BRASS_SKA, "h.h.h---h.h.....", BRASS, 0, 0.5f, 0.0f, "CX")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Ska", "Ska punk / reggae-punk californiano 90s", 104, 56, 4, "I IV I V", "Ska");
        b.hint ("Mezcla de punk, reggae y dub: versos de reggae relajado y coros de guitarra distorsionada.")
         .kit ("acoustic:2", DR_ROCK)
         .d ("kick", "x.......x.......").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_BASS_PICK, "x..5..8.x..5..3.", B_ROCK, 0, 0.85f)
         .part ("Guitarra skank", I_GTR_CLEAN, "....c.......c...", K_SKANK, 0, 0.45f, 0.25f, "BIX")
         .part ("Guitarra coro", I_GTR_DIST, "r.r.r.r.r.r.r.r.", G_DIST, 0, 0.45f, -0.25f, "C")
         .part ("Organo", I_BUBBLE, "..c.c...c.c.c.c.", K_ORGAN, 0, 0.3f, -0.1f, "B")
         .master (M_LOUD);
        add (b);
    }

    // =========================================================================================
    // ROCK
    {
        B b ("Rock", "Rock and roll 50s", 168, 66, 4, "I I I I IV IV I I V IV I V", "Rock and roll");
        b.hint ("Blues de 12 compases con shuffle: contrabajo caminando, piano boogie y guitarra.")
         .kit ("acoustic:5", DR_ROOM)
         .d ("kick", "x.......x.......").d ("snare", "....x.......x...").d ("ride", "x.xxx.xxx.xxx.xx")
         .part ("Contrabajo", I_UPRIGHT, "x...3...5...6...", B_ROUND, 0, 0.85f)
         .part ("Piano", I_PIANO, "c.c.c.c.c.c.c.c.", K_PIANO, 0, 0.45f, 0.15f, "BICX")
         .part ("Guitarra", I_GTR_CRUNCH, "1.5.6.5.1.5.6.5.", G_CRUNCH, 0, 0.45f, -0.2f, "BC")
         .part ("Saxo", I_SAX, "c-------c---....", BRASS, 0, 0.35f, 0.25f, "C")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Rock", "Rockabilly", 180, 64, 7, "I I IV I V IV I V", "Rock and roll");
        b.hint ("Contrabajo slap, caja con escobilla, guitarra con eco de cinta.")
         .kit ("acoustic:5", DR_ROOM)
         .d ("snare", "..x...x...x...x.").d ("kick", "x.......x.......").d ("ch", "....x.......x...")
         .part ("Contrabajo", I_UPRIGHT, "x.8.5.8.x.8.5.8.", B_ROUND, 0, 0.85f)
         .part ("Guitarra", I_GTR_CLEAN, "1.5.6.5.1.5.6.5.", "delay:timeL=120,timeR=120,fb=20,mix=25;reverb:room=35,wet=12", 0, 0.5f, 0.2f, "BICX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Rock", "Hard rock 70s", 124, 52, 9, "I bVII IV I", "Rock");
        b.hint ("Riffs de guitarra con crunch, bateria grande de sala, bajo con pua y organo.")
         .kit ("acoustic:0", DR_ROCK)
         .d ("kick", "x.....x.x.......").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("crash", "x...............................")
         .part ("Bajo", I_BASS_PICK, "x.x.x.x.x.x.x.x.", B_ROCK, 0, 0.85f)
         .part ("Guitarra", I_GTR_CRUNCH, "r.r..r.rr.r..r..", G_CRUNCH, 0, 0.55f, -0.3f, "BICX")
         .part ("Guitarra 2", I_GTR_DIST, "r-------r-------", G_DIST, 0, 0.45f, 0.3f, "C")
         .part ("Organo", I_ORGAN, "c---------------", K_ORGAN, 0, 0.3f, 0.0f, "CX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Rock", "Rock de estadio (pisoton y palmas)", 82, 50, 4, "i i bVI bVII", "Rock");
        b.hint ("El ritmo de estadio de pisotones y palmas, coros grandes, guitarra y piano.")
         .kit ("acoustic:6", DR_ROCK)
         .d ("kick", "x.x.....x.x.....").d ("clap", "....x.......x...").d ("crash", "x...............................")
         .part ("Bajo", I_BASS_PICK, "x...............", B_ROCK, 0, 0.75f, 0.0f, "CX")
         .part ("Guitarra", I_GTR_DIST, "r-------r-------", G_DIST, 0, 0.5f, -0.3f, "CX")
         .part ("Piano", I_PIANO, "c-------c-------", K_PIANO, 0, 0.4f, 0.2f, "BC")
         .part ("Coro", I_CHOIR, "c-------c-------", K_PAD, 0, 0.35f, 0.0f, "C")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Rock", "Rock pop teatral 70s (piano y coros)", 76, 52, 10, "I vi IV V", "Balada");
        b.hint ("Balada de rock con piano protagonista, armonias de coro apiladas y solo de guitarra.")
         .kit ("acoustic:6", DR_ROCK)
         .d ("kick", "x.......x.x.....").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_BASS_E, "x.......5...x...", B_ROUND, 0, 0.8f)
         .part ("Piano", I_PIANO, "w.c.c.c.w.c.c.c.", K_PIANO, 0, 0.55f, 0.1f, "BICX")
         .part ("Coro", I_CHOIR, "h-------h-------", K_PAD, 0, 0.35f, 0.0f, "CX")
         .part ("Guitarra solista", I_GTR_DIST, "8---5---3---5---", G_DIST, 1, 0.35f, -0.25f, "X")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Rock", "Punk britanico finales de los 70", 150, 50, 2, "I IV V IV", "Punk");
        b.hint ("Punk directo: corcheas en el bajo, power chords, caja en 2 y 4, energia de garaje.")
         .kit ("acoustic:2", DR_ROCK)
         .d ("kick", "x...x.x.x...x.x.").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("crash", "x...............................")
         .part ("Bajo", I_BASS_PICK, "x.x.x.x.x.x.x.x.", B_ROCK, 0, 0.85f)
         .part ("Guitarra", I_GTR_DIST, "r.r.r.r.r.r.r.r.", G_DIST, 0, 0.55f, -0.3f, "BICX")
         .part ("Guitarra 2", I_GTR_CRUNCH, "r-.r-.r.r-.r-.r.", G_CRUNCH, 0, 0.45f, 0.3f, "C")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Rock", "Punk rock", 180, 50, 9, "I V vi IV", "Punk");
        b.hint ("Punk rapido: bombo y caja alternando, power chords en corcheas.")
         .kit ("acoustic:2", DR_ROCK)
         .d ("kick", "x...x...x...x...").d ("snare", "..x...x...x...x.").d ("crash", "x.......x.......")
         .part ("Bajo", I_BASS_PICK, "x.x.x.x.x.x.x.x.", B_ROCK, 0, 0.85f)
         .part ("Guitarra", I_GTR_DIST, "r.r.r.r.r.r.r.r.", G_DIST, 0, 0.55f, -0.3f, "BICX")
         .part ("Guitarra 2", I_GTR_DIST, "r.r.r.r.r.r.r.r.", G_DIST, 0, 0.5f, 0.3f, "BC")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Rock", "Thrash metal", 190, 50, 4, "i bII i bVI", "Metal");
        b.hint ("Skank beat de thrash: bombo y caja alternando en corcheas, riffs en semicorcheas silenciadas.")
         .kit ("acoustic:1", DR_METAL)
         .d ("kick", "x...x...x...x...").d ("snare", "..x...x...x...x.").d ("crash", "x...x...x...x...")
         .part ("Bajo", I_BASS_PICK, "xxxxxxxxxxxxxxxx", B_ROCK, 0, 0.8f)
         .part ("Guitarra izq.", I_GTR_DIST, "rrrrrrr.rrr.r.r.", G_DIST, 0, 0.5f, -0.6f, "BICX")
         .part ("Guitarra der.", I_GTR_DIST, "rrrrrrr.rrr.r.r.", G_DIST, 0, 0.5f, 0.6f, "BCX")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Rock", "Heavy metal", 140, 50, 4, "i bVI bVII i", "Metal");
        b.hint ("Galope de heavy clasico, doble guitarra en armonia y bajo pegado al bombo.")
         .kit ("acoustic:1", DR_METAL)
         .d ("kick", "x.xxx.xxx.xxx.xx").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_BASS_PICK, "x.xxx.xxx.xxx.xx", B_ROCK, 0, 0.8f)
         .part ("Guitarra izq.", I_GTR_DIST, "r.rrr.rrr.rrr.rr", G_DIST, 0, 0.5f, -0.6f, "BICX")
         .part ("Guitarra der.", I_GTR_DIST, "r.rrr.rrr.rrr.rr", G_DIST, 0, 0.5f, 0.6f, "BCX")
         .part ("Armonia", I_GTR_DIST, "t-------t-------", G_DIST, 0, 0.35f, 0.0f, "C")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Rock", "Nu metal (finales de los 90)", 100, 50, 2, "i i bII i", "Nu metal");
        b.hint ("Afinacion muy grave, riffs sincopados pegados al bombo, versos con groove de hip hop y scratches.")
         .kit ("acoustic:7", DR_METAL)
         .d ("kick", "x..x..x.x.x.....").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("oh", "..............x.")
         .part ("Bajo", I_BASS_SLAP, "x..x..x.x.x.....", B_ROCK, -1, 0.85f)
         .part ("Guitarra izq.", I_GTR_DIST, "r..r..r.r.r.....", G_DIST, -1, 0.5f, -0.6f, "CX")
         .part ("Guitarra der.", I_GTR_DIST, "r..r..r.r.r.....", G_DIST, -1, 0.5f, 0.6f, "CX")
         .part ("Guitarra verso", I_GTR_CLEAN, "a...a...a...a...", G_CLEAN, 0, 0.35f, 0.3f, "BI")
         .part ("Scratch", "sfx|Scratch", "........c.c.....", "", 0, 0.3f, -0.2f, "BC")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Rock", "Metal alternativo (cambios bruscos)", 110, 50, 4, "i bII bIII bII", "Nu metal");
        b.hint ("Metal con escalas frigias, toms tribales y cambios de energia: versos nerviosos y coros enormes.")
         .kit ("acoustic:1", DR_METAL)
         .d ("kick", "x.x...x.x.x...x.").d ("snare", "....x.......x...").d ("tomL", "..........x.x...").d ("tomH", "......x.x.......").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_BASS_PICK, "x.x...x.x.x...x.", B_ROCK, 0, 0.85f)
         .part ("Guitarra izq.", I_GTR_DIST, "rrr.rr.rrrr.rr.r", G_DIST, 0, 0.5f, -0.6f, "BICX")
         .part ("Guitarra der.", I_GTR_DIST, "r-------r-------", G_DIST, 0, 0.5f, 0.6f, "C")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Rock", "Post-grunge / rock alternativo 2000", 76, 50, 2, "I V vi IV", "Rock");
        b.hint ("Baladas de rock grandes: versos arpegiados limpios y coros con muro de guitarras.")
         .kit ("acoustic:0", DR_ROCK)
         .d ("kick", "x.....x.x.......").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("oh", "x.......x.......")
         .part ("Bajo", I_BASS_PICK, "x.x.x.x.x.x.x.x.", B_ROCK, 0, 0.8f)
         .part ("Guitarra limpia", I_GTR_CLEAN, "a.a.a.a.a.a.a.a.", G_CLEAN, 0, 0.45f, 0.3f, "BIX")
         .part ("Muro izq.", I_GTR_DIST, "r-------r-------", G_DIST, 0, 0.5f, -0.6f, "C")
         .part ("Muro der.", I_GTR_DIST, "r-------r-------", G_DIST, 0, 0.5f, 0.6f, "C")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Rock", "Rock pop 80s", 126, 50, 9, "vi IV I V", "Rock");
        b.hint ("Caja con reverb grande, sinte brass, bajo en corcheas y guitarra con chorus.")
         .kit ("acoustic:6", DR_ROCK)
         .d ("kick", "x.......x.x.....").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("tomL", "..............................xx")
         .part ("Bajo", I_BASS_PICK, "x.x.x.x.x.x.x.x.", B_ROCK, 0, 0.8f)
         .part ("Sinte", "ws|Metales: Synth brass 80s", "c-------c---c---", K_PAD, 0, 0.45f, 0.2f, "BICX")
         .part ("Guitarra", I_GTR_CLEAN, "a.a.a.a.a.a.a.a.", G_CLEAN, 0, 0.4f, -0.3f, "BCX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Rock", "Rock en espanol argentino (piano rock)", 118, 50, 0, "I V vi IV", "Rock");
        b.hint ("Rock de cancion con piano protagonista, bajo melodico, guitarras y sintes de los 80.")
         .kit ("acoustic:0", DR_ROCK)
         .d ("kick", "x.....x.x.......").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_BASS_E, "x...x.5.x...8.5.", B_ROUND, 0, 0.8f)
         .part ("Piano", I_PIANO, "w.c.c.c.w.c.c.c.", K_PIANO, 0, 0.55f, 0.1f, "BICX")
         .part ("Guitarra", I_GTR_CRUNCH, "c-.c-.c.c-.c-.c.", G_CRUNCH, 0, 0.4f, -0.3f, "BCX")
         .part ("Sinte", I_PAD, "c---------------", K_PAD, 0, 0.3f, 0.3f, "C")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Rock", "Rock alternativo mexicano (con jarana)", 112, 52, 7, "I IV V IV", "Rock");
        b.hint ("Rock alternativo eclectico: jarana o cuatro rasgueado, bateria de rock, bajo funky y teclados.")
         .kit ("acoustic:3", DR_ROOM)
         .d ("kick", "x.....x...x.....").d ("snare", "....x.......x...").d ("ch", "x.xxx.xxx.xxx.xx")
         .part ("Bajo", I_BASS_E, "x..x..5.x.<.x...", B_ROUND, 0, 0.8f)
         .part ("Jarana", I_CUATRO, "c.cc.cc.c.cc.cc.", G_CLEAN, 0, 0.45f, 0.25f, "BICX")
         .part ("Guitarra", I_GTR_CRUNCH, "r-......r-......", G_CRUNCH, 0, 0.4f, -0.3f, "C")
         .part ("Organo", I_ORGAN, "c---------------", K_ORGAN, 0, 0.3f, 0.0f, "X")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Rock", "Rock pop venezolano 2000s", 128, 50, 4, "I V vi IV", "Rock");
        b.hint ("Rock pop de guitarras brillantes, coros pegadizos, bajo en corcheas y bateria enfatica.")
         .kit ("acoustic:0", DR_ROCK)
         .d ("kick", "x...x.x.x...x.x.").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("oh", "..............x.")
         .part ("Bajo", I_BASS_PICK, "x.x.x.x.x.x.x.x.", B_ROCK, 0, 0.8f)
         .part ("Guitarra", I_GTR_CRUNCH, "c.c.c.c.c.c.c.c.", G_CRUNCH, 0, 0.45f, -0.3f, "BICX")
         .part ("Guitarra coro", I_GTR_DIST, "r-------r-------", G_DIST, 0, 0.45f, 0.3f, "C")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Rock", "Rock pop latino 80s (balada rock)", 84, 50, 2, "I iii IV V", "Balada");
        b.hint ("Balada de rock latino de los 80: voz al frente, guitarra con chorus, sintes y caja grande.")
         .kit ("acoustic:6", DR_ROCK)
         .d ("kick", "x.......x.x.....").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_FRETLESS, "x-------5---x---", B_ROUND, 0, 0.8f)
         .part ("Guitarra", I_GTR_CLEAN, "a.a.a.a.a.a.a.a.", G_CLEAN, 0, 0.4f, -0.3f, "BICX")
         .part ("Sinte", I_PAD, "c---------------", K_PAD, 0, 0.35f, 0.3f, "BICX")
         .part ("Guitarra solista", I_GTR_DIST, "8---5---6---5---", G_DIST, 1, 0.35f, 0.0f, "X")
         .master (M_SOFT);
        add (b);
    }

    // =========================================================================================
    // POP Y BALADA
    {
        B b ("Pop", "Pop", 118, 50, 7, "I V vi IV", "Pop");
        b.hint ("Pop actual: palmas, bombo firme, piano, pad y bajo sinte.")
         .kit ("dm:dm909|909 garage", DR_PUNCH)
         .d ("kick", "x.......x.x.....").d ("clap", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("shaker", "x.xxx.xxx.xxx.xx")
         .part ("Bajo", "ws|Bajo: Sinte redondo", "x..x..x.x..x..x.", B_ROUND, 0, 0.85f)
         .part ("Piano", I_PIANO, "c..c..c.c..c..c.", K_PIANO, 0, 0.45f, 0.15f, "BICX")
         .part ("Pad", I_PAD, "c---------------", K_PAD, 0, 0.3f, -0.15f, "ICX")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Pop", "Pop latino 2000s (guitarras y percusion)", 104, 50, 9, "i bVI bIII bVII", "Pop");
        b.hint ("Pop latino de los 2000: guitarra acustica rasgueada, guitarra electrica, percusion y bajo pegado al bombo.")
         .kit ("acoustic:3", DR_ROOM)
         .d ("kick", "x.....x...x.....").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("shaker", "x.xxx.xxx.xxx.xx")
         .part ("Bajo", I_BASS_E, "x.....x...x...5.", B_ROUND, 0, 0.85f)
         .part ("Acustica", I_GTR_AC, "c.cc.cc.c.cc.cc.", G_CLEAN, 0, 0.45f, 0.25f, "BICX")
         .part ("Electrica", I_GTR_DIST, "r-------r-------", G_DIST, 0, 0.4f, -0.3f, "C")
         .part ("Congas", P_CONGAS, "u.p.q.p.u.p.p.p.", PERC, 0, 0.35f, 0.3f, "BC")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Pop", "Pop latino con dembow", 96, 50, 4, "i bVI bIII bVII", "Reggaeton");
        b.hint ("Pop cruzado con dembow: guitarra acustica, bajo sub, aro de dembow y pad.")
         .kit ("latin:1", DR_URB)
         .d ("kick", "x...x...x...x...").d ("rim", "...x..x....x..x.").d ("clap", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_SUBREG, "x--x..x.x--x..x.", B_SUB, 0, 0.85f)
         .part ("Acustica", I_GTR_AC, "c.cc.cc.c.cc.cc.", G_CLEAN, 0, 0.45f, 0.25f, "BICX")
         .part ("Pad", I_PAD, "c---------------", K_PAD, 0, 0.3f, -0.2f, "CX")
         .master (M_URB);
        add (b);
    }
    {
        B b ("Pop", "Balada pop (piano)", 70, 50, 2, "I V vi IV", "Balada");
        b.hint ("Balada de piano: arpegios, cuerdas que entran en el coro y bateria suave.")
         .kit ("acoustic:4", DR_ROOM)
         .d ("kick", "x.......x.......").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_BASS_E, "x-------5---x---", B_ROUND, 0, 0.75f, 0.0f, "CX")
         .part ("Piano", I_PIANO, "a.a.a.a.a.a.a.a.", K_PIANO, 0, 0.55f, 0.0f, "BICX")
         .part ("Cuerdas", I_STR_SLOW, "c---------------", K_STR, 0, 0.35f, 0.0f, "CX")
         .master (M_SOFT);
        add (b);
    }
    {
        B b ("Pop", "Balada de cantautor latino 80s-90s", 72, 52, 7, "I iii IV V", "Balada");
        b.hint ("Balada latina de los 80-90: piano, cuerdas, bajo fretless, guitarra acustica y bateria con reverb.")
         .kit ("acoustic:4", DR_ROOM)
         .d ("kick", "x.......x.x.....").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", I_FRETLESS, "x-------5---x---", B_ROUND, 0, 0.75f)
         .part ("Piano", I_PIANO, "w.c.a.c.w.c.a.c.", K_PIANO, 0, 0.5f, 0.1f, "BICX")
         .part ("Cuerdas", I_STRINGS, "c---------------", K_STR, 0, 0.35f, -0.1f, "CX")
         .part ("Acustica", I_GTR_AC, "a.a.a.a.a.a.a.a.", G_CLEAN, 0, 0.35f, 0.3f, "BC")
         .part ("Saxo", I_SAX, "8---5---3---5---", BRASS, 1, 0.3f, -0.3f, "X")
         .master (M_SOFT);
        add (b);
    }

    // =========================================================================================
    // ELECTRONICA
    {
        B b ("Electronica", "House", 124, 52, 0, "vi7 ii7 V I", "EDM / House");
        b.hint ("Bombo en negras, palmas en 2 y 4, charles abierto a contratiempo, piano de house y bajo a contratiempo.")
         .kit ("dm:dm909|909 house", DR_EDM)
         .d ("kick", "x...x...x...x...").d ("clap", "....x.......x...").d ("oh", "..x...x...x...x.").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", "bass303|Bajo house redondo", "..x...x...x..xx.", B_ROUND, 0, 0.85f)
         .part ("Piano", "ws|Piano: House de los 90", "c..c..c...c..c..", K_PIANO, 0, 0.5f, 0.1f, "BICX")
         .part ("Pad", I_PAD, "c---------------", K_PAD, 0, 0.3f, -0.15f, "IX")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Electronica", "Techno", 130, 50, 9, "i i i i", "Techno");
        b.hint ("Techno: 909 duro, rumble de bajo, acid y percusion hipnotica.")
         .kit ("dm:dm909|909 techno duro", DR_EDM)
         .d ("kick", "x...x...x...x...").d ("oh", "..x...x...x...x.").d ("ch", "xxxxxxxxxxxxxxxx").d ("rim", "...x.....x....x.")
         .part ("Bajo", "bass303|Bajo techno oscuro", ".xx..xx..xx..xx.", B_SUB, 0, 0.8f)
         .part ("Acid", "bass303|Acid clasico", "x.8.x.5.x.7.8.x.", K_PLUCK, 1, 0.4f, 0.15f, "CX")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Electronica", "Eurodance 90s", 136, 50, 9, "i bVI bVII i", "EDM / House");
        b.hint ("Dance de los 90: bombo en negras, bajo a contratiempo en octavas, stabs de piano y sintes.")
         .kit ("dm:dm909|909 trance", DR_EDM)
         .d ("kick", "x...x...x...x...").d ("clap", "....x.......x...").d ("oh", "..x...x...x...x.").d ("ch", "x.x.x.x.x.x.x.x.")
         .part ("Bajo", "ws|Bajo: Pulso", "..x8..x8..x8..x8", B_ROUND, 0, 0.85f)
         .part ("Stab", "ws|Synth: Stab de house", "c..c..c...c..c..", K_PLUCK, 0, 0.5f, 0.15f, "BICX")
         .part ("Lead", "ws|Lead: Supersierra", "a.a.a.a.a.a.a.a.", K_PLUCK, 1, 0.35f, -0.15f, "C")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Electronica", "EDM / big room", 128, 50, 5, "i bVI bIII bVII", "EDM / House");
        b.hint ("Subidas y drops: bombo enorme, supersierras, bajo a contratiempo.")
         .kit ("dm:dm909|909 house", DR_EDM)
         .d ("kick", "x...x...x...x...").d ("clap", "....x.......x...").d ("oh", "..x...x...x...x.")
         .part ("Bajo", "bass303|Bajo profundo (con sub)", "..x...x...x...x.", B_SUB, 0, 0.85f)
         .part ("Supersierra", "ws|Pad: Supersierra trance", "c..c..c.c..c..c.", K_PAD, 0, 0.45f, 0.0f, "CX")
         .part ("Pluck", "pluck|Pluck de house tropical", "a.a.a.a.a.a.a.a.", K_PLUCK, 0, 0.4f, 0.15f, "BI")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Electronica", "Trance", 138, 50, 9, "i bVI bIII bVII", "Trance");
        b.hint ("Bajo rodante en semicorcheas, arpegios, pads supersierra y 909.")
         .kit ("dm:dm909|909 trance", DR_EDM)
         .d ("kick", "x...x...x...x...").d ("clap", "....x.......x...").d ("oh", "..x...x...x...x.")
         .part ("Bajo", "bass303|Bajo house redondo", ".xxx.xxx.xxx.xxx", B_SUB, 0, 0.8f)
         .part ("Arpegio", "ws|Synth: Arpegio brillante", "aaaaaaaaaaaaaaaa", K_PLUCK, 0, 0.4f, 0.15f, "BICX")
         .part ("Pad", "ws|Pad: Supersierra trance", "c---------------", K_PAD, 0, 0.4f, -0.15f, "CX")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Electronica", "Drum and bass", 174, 50, 4, "i i bVI bVII", "Drum & bass");
        b.hint ("Breakbeat de dos pasos a 174, bajo reese y pads atmosfericos.")
         .kit ("dm:dm909|909 garage", DR_EDM)
         .d ("kick", "x.........x.....").d ("snare", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("rim", ".......o......o.")
         .part ("Reese", "bass303|Reese / distorsionado", "x-------x-----x-", B_SUB, 0, 0.8f)
         .part ("Pad", I_PAD_ICE, "c---------------", K_PAD, 0, 0.4f, 0.0f, "BICX")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Electronica", "Electro / Miami bass", 130, 50, 9, "i i bVII bVI", "EDM / House");
        b.hint ("808 de Miami: bombo largo, palmas, cencerro y bajo grave.")
         .kit ("dm:dm808|808 Miami bass", DR_EDM)
         .d ("kick", "x.....x...x.....").d ("clap", "....x.......x...").d ("ch", "x.x.x.x.x.x.x.x.").d ("cowbell", "..x.....x.x.....")
         .part ("Bajo", I_SUB808, "x.....x...x.....", B_SUB, 0, 0.9f)
         .part ("Sinte", "ob8|POLY - Teclas brillantes", "c..c..c.........", K_PLUCK, 0, 0.4f, 0.15f, "BICX")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Electronica", "Freestyle 80s", 118, 50, 2, "i bVI bVII i", "Pop");
        b.hint ("Freestyle latino de los 80: 707, bajo sinte en semicorcheas y stabs.")
         .kit ("dm:dm707|707 freestyle", DR_EDM)
         .d ("kick", "x..x..x...x.....").d ("snare", "....x.......x...").d ("ch", "xxxxxxxxxxxxxxxx").d ("tomH", "..............xx")
         .part ("Bajo", "ob8|BAJO - Bajo OB 4 polos", "x.x8x.x8x.x8x.x8", B_ROUND, 0, 0.85f)
         .part ("Stab", "ob8|METALES - Stab de metales 80s", "c..c..c.........", K_PLUCK, 0, 0.45f, 0.15f, "BICX")
         .master (M_LOUD);
        add (b);
    }

    // =========================================================================================
    // JAZZ, FUNK Y MAS
    {
        B b ("Jazz / Funk", "Jazz swing", 140, 66, 5, "ii7 V7 IM7 VI7", "Jazz");
        b.hint ("Ride de jazz, charles con el pie en 2 y 4, contrabajo caminando y piano comping.")
         .kit ("acoustic:5", DR_JAZZ)
         .d ("ride", "x...x.xxx...x.xx").d ("pedal", "....x.......x...").d ("snare", "..........o.....")
         .part ("Contrabajo", I_UPRIGHT, "x...3...5...<...", B_ROUND, 0, 0.85f)
         .part ("Piano", I_PIANO, "....c-......c-..", K_PIANO, 0, 0.45f, 0.15f, "BICX")
         .part ("Saxo", I_SAX, "8---7---5---3---", BRASS, 1, 0.3f, -0.2f, "C")
         .master (M_SOFT);
        add (b);
    }
    {
        B b ("Jazz / Funk", "Bossa nova", 130, 50, 7, "IM7 IM7 ii7 V7", "Bossa nova");
        b.hint ("Cross-stick de bossa, shaker, guitarra de nylon con patron de bossa y bajo en 1 y 3.")
         .kit ("acoustic:5", DR_JAZZ)
         .d ("rim", "x..x..x...x..x..").d ("shaker", "x.xxx.xxx.xxx.xx").d ("kick", "x..x....x..x....")
         .part ("Bajo", I_UPRIGHT, "x..5x..5x..5x..5", B_ROUND, 0, 0.8f)
         .part ("Guitarra", I_NYLON, "c.cc.c..c.cc.c..", G_CLEAN, 0, 0.5f, 0.15f, "BICX")
         .part ("Flauta", I_FLUTE, "8-------5-------", K_STR, 1, 0.3f, -0.2f, "C")
         .master (M_SOFT);
        add (b);
    }
    {
        B b ("Jazz / Funk", "Funk", 104, 54, 4, "i7 i7 iv7 i7", "R&B");
        b.hint ("Funk: charles en semicorcheas con fantasmas, bajo slap sincopado, clavinet y metales.")
         .kit ("acoustic:3", DR_PUNCH)
         .d ("kick", "x.....x...x..x..").d ("snare", "....x..o.o..x..o").d ("ch", "xxxxxxxxxxxxxxxx")
         .part ("Bajo", I_BASS_SLAP, "x..8..x.x.<.x.8.", B_ROUND, 0, 0.85f)
         .part ("Clavinet", "latinws|TECLAS - Clavinet funk", ".c.c..c..c.c..c.", K_EP, 0, 0.45f, 0.2f, "BICX")
         .part ("Guitarra", I_GTR_CLEAN, "c.c.c.c.c.c.c.c.", G_CLEAN, 0, 0.35f, -0.25f, "BC")
         .part ("Metales", I_BRASS_FNK, "h.....h.h---....", BRASS, 0, 0.45f, 0.0f, "CX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Jazz / Funk", "Blues shuffle", 92, 66, 9, "I7 IV7 I7 I7 IV7 IV7 I7 I7 V7 IV7 I7 V7", "Blues");
        b.hint ("Blues de 12 compases con shuffle: bajo boogie, piano, armonica y guitarra.")
         .kit ("acoustic:0", DR_ROOM)
         .d ("kick", "x.......x.......").d ("snare", "....x.......x...").d ("ch", "x.xxx.xxx.xxx.xx")
         .part ("Bajo", I_BASS_E, "x.3.5.6.8.6.5.3.", B_ROUND, 0, 0.85f)
         .part ("Guitarra", I_GTR_CRUNCH, "1.5.6.5.1.5.6.5.", G_CRUNCH, 0, 0.45f, -0.3f, "BICX")
         .part ("Piano", I_PIANO, "..c...c...c...c.", K_PIANO, 0, 0.35f, 0.25f, "BC")
         .part ("Armonica", I_HARMONICA, "8---7---5---3---", BRASS, 1, 0.35f, 0.0f, "CX")
         .master (M_TAPE);
        add (b);
    }
    {
        B b ("Jazz / Funk", "Samba / batucada", 100, 50, 2, "I VI7 ii7 V7", "Afrobeats");
        b.hint ("Surdo, caja, agogo y pandeiro; guitarra y bajo de samba.")
         .kit ("latin:3", DR_LATIN)
         .d ("kick", "....x.......x...").d ("snare", "x.xxx.xxx.xxx.xx").d ("cowbell", "x..x..x...x..x..").d ("shaker", "xxxxxxxxxxxxxxxx")
         .part ("Bajo", I_BASS_E, "x...5...x...5...", B_ROUND, 0, 0.8f)
         .part ("Guitarra", I_NYLON, "c.cc.cc.c.cc.cc.", G_CLEAN, 0, 0.45f, 0.2f, "BICX")
         .part ("Surdo", P_SURDO, "u...p...u...p...", PERC, 0, 0.5f, 0.0f, "BICX")
         .part ("Agogo", P_AGOGO, "p.q.p..qp.q.p..q", PERC, 0, 0.35f, -0.3f, "BC")
         .master (M_LOUD);
        add (b);
    }
    {
        B b ("Jazz / Funk", "Calipso / steel band", 116, 54, 0, "I IV V7 I", "Pop");
        b.hint ("Steel drums, bajo saltarin y percusion caribena.")
         .kit ("latin:10", DR_LATIN)
         .d ("kick", "x.......x.......").d ("rim", "...x..x....x..x.").d ("shaker", "x.xxx.xxx.xxx.xx").d ("cowbell", "x...x...x...x...")
         .part ("Bajo", I_BASS_E, "x..5..8.x..5..3.", B_ROUND, 0, 0.8f)
         .part ("Steel drum", "percus|Steel drum;latinws|MALLETS - Steel pan", "a.a.a.a.a.a.a.a.", PERC, 0, 0.5f, 0.15f, "BICX")
         .master (M_SOFT);
        add (b);
    }
    return v;
}
}
