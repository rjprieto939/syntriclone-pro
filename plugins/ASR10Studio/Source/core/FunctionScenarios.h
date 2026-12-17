#pragma once
// Recorridos de las funciones del ASR-10 con el sistema operativo real (OS 3.53 y EPROM 1.5b del usuario),
// tal como se hacen en el panel. Cada uno arranca una maquina nueva desde el disquete del sistema.
// Los usan Asr10Tests (con ASR10_ROMS) y asr10_functest ("scenario NOMBRE"). Sintaxis: core/PanelScript.h.
// Botones: 02.. pistas, 05 EDIT, 06 COMMAND, 0f INST, 15 SEQ, 1b SYSTEM, 1a LOAD, 20 SAMPLE, 23 ENTER,
// 21 CANCEL, 0a/0b arriba/abajo, 10/11 izquierda/derecha, 03 RECORD, 1d PLAY, 17 STOP;
// paginas 6/7/8 = 1e/1f/24. "05;05" entra y sale de EDIT: deja el panel en el modo de tocar.
#include <string>
#include <vector>

namespace asr10
{
    struct FunctionScenario
    {
        const char* name;
        const char* title;
        bool needsHd;       // disco SCSI 0 en blanco
        bool needsCd;       // CD-ROM en SCSI 2 hecho con el disco del recorrido anterior
        const char* script;
        bool bootFromHd = false;   // arranca sin disquete, del disco SCSI 0 del recorrido anterior
    };

    // sampleo de un La de 440 Hz (2 s, -12 dB) en la pista 1, con la raiz por defecto (Do4 = 60)
    #define XS10_SAMPLE_SINE "20;02;r=800;23;i=440,0.25,2;r=2600;23;w=ROOT;23;r=500;i=0;05;05;"

    inline const std::vector<FunctionScenario>& functionScenarios()
    {
        static const std::vector<FunctionScenario> list = {
            { "atrk", "Audio Tracks: monitor, grabar con RECORD+PLAY, descartar, guardar y reproducir", false, false,
              "05;05;15;r=500;c=SEQUENCE 01;lv=0000;"
              "i=440;a=0;lv=1000;a=0;lv=1010;r=300;o=1000,440;G=0.1;"            // A elegida + Source Monitor: se oye la entrada
              "a=0;lv=1000;r=300;o=500,440;g=0.01;a=0;lv=1010;"                   // sin monitor no se oye
              "x=03,1d;r=5000;17;w=KEEP TRACK;21;r=1500;i=0;1d;r=300;o=1500,440;g=0.01;17;r=500;"   // CANCEL: no queda nada
              "i=440;x=03,1d;r=5000;17;w=KEEP TRACK;23;r=1500;i=0;1d;r=300;o=1500,440;G=0.1;17;r=500;"   // ENTER: queda y suena
              "a=1;lv=0110;a=1;lv=0111" },   // la B: elegida (el monitor de A sigue), luego tambien su monitor

            { "song", "Modo cancion: dos secuencias, EDIT SONG STEPS, tocar, guardar, borrar y volver a cargar", false, false,
              "1a;0a;23;02;w=LOADED;05;05;15;r=500;c=SEQUENCE 01;"
              "x=03,1d;r=1850;k=60;r=100;k=60;r=100;k=60;r=100;k=60;r=50;17;w=KEEP TRACK;23;r=500;"
              "06;15;s=CREATE NEW SEQUENCE;23;e=COMPLETED;05;05;15;c=SEQUENCE 02;"
              "x=03,1d;r=1850;k=64;r=100;k=64;r=100;k=67;r=100;k=67;r=50;17;w=KEEP TRACK;23;r=500;"
              "06;15;s=EDIT SONG STEPS;23;0a;c=SEQUENCE 01;11;11;0a;c=0#02;10;10;10;c=INS;23;r=500;"   // paso 1: SEQ 01 x2
              "c=0%01;0a;0a;c=SEQUENCE 02;10;23;r=500;c=0(01;21;05;05;15;r=300;c=SONG;"            // paso 2: SEQ 02 x1
              "M;1d;r=7300;17;Z=60,60,60,60,60,60,60,60,64,64,67,67,60;T=100;"
              "06;15;s=SAVE SONG + ALL SEQS;23;n=PRUEBA SONG;e=COMPLETED;"
              "06;15;s=ERASE SONG + ALL SEQS;23;e=COMPLETED;05;05;15;r=300;M;1d;r=3000;17;Nx=0;"
              "1a;s=PRUEBA SONG;23;w=LOADED;05;05;15;r=300;c=PRUEBA SONG;"
              "M;1d;r=7300;17;Z=60,60,60,60,60,60,60,60,64,64,67,67,60" },

            { "edit", "Edicion de muestras: normalizar, fundido, invertir, modos, truncar, loop, cross fade, tiempo y frecuencia", false, false,
              XS10_SAMPLE_SINE
              "q=60,3000;F=440;du=1900;pq=0.1;q=72,3000;F=880;"                    // raiz y octava (mitad de duracion)
              "06;1e;s=NORMALIZE GAIN;23;e=COMPLETED;05;05;q=60,3000;pk=0.2;F=440;"
              "06;1e;s=FADE OUT;23;23;23;23;ad=5,720;23;e=COMPLETED;05;05;q=60,3000;de=0.75;"
              "05;24;fl=MODE=;0a;c=BACKWARD;05;05;q=60,3000;cr=1.2;05;24;fl=MODE=;0b;c=FORWARD-NO;05;05;"
              "06;1f;s=REVERSE DATA;23;23;23;23;ad=5,720;23;e=COMPLETED;05;05;q=60,3000;cr=1.2;"
              "06;1f;s=REVERSE DATA;23;23;23;23;ad=5,720;23;e=COMPLETED;05;05;q=60,3000;de=0.75;"
              "05;24;fl=MODE=;fr=SAMPLE END;11;ad=5,700;ad=5,360;05;05;q=60,3000;du=1200;dl=1450;"
              "06;24;s=TRUNCATE WAVESAMPLE;23;e=COMPLETED;05;24;fl=MODE=;fr=LOOPEND=3;05;05;q=60,3000;du=1200;dl=1450;"
              "05;24;fl=MODE=;0a;0a;c=LOOP FORWARD;05;05;q=60,4000;du=3500;F=440;"
              "05;24;fl=MODE=;fr=LOOPSTART;11;ad=5,700;ad=5,250;05;05;06;24;s=CROSS FADE LOOP;23;e=COMPLETED;05;05;q=60,4000;du=3500;pq=0.31;F=440;"
              "05;24;fl=MODE=;0b;0b;c=FORWARD-NO;05;05;"
              "06;24;s=CONVERT SAMPLE RATE;23;0b;0b;0b;c=3)7;e=COMPLETED;05;24;fl=MODE=;fr=SAMPLE END=4;05;05;q=60,3000;F=440;du=1200;dl=1450;"
              "06;24;s=TIME COMPRESS/EXPAND;23;ad=5,700;ad=5,20;c=AMOUNT=5!00;23;ad=5,700;ad=5,8;c=QUALITY =0;23;w=KEEP;23;r=3000;"
              "05;05;q=60,3000;F=440;du=500;dl=900" },

            { "scsi", "SCSI: formatear un disco, sampleo, guardar el instrumento y cargarlo de nuevo", true, false,
              "06;1b;s=FORMAT SCSI;23;e=COPY OS;21;w=COMPLETED;"
              XS10_SAMPLE_SINE
              "06;0f;s=SAVE INSTRUMENT;23;n=LA 440;e=COMPLETED;"
              "06;0f;s=DELETE INSTRUMENT;23;e=COMPLETED;05;05;q=60,1500;pq=0.01;"
              "1a;c=LA 440;23;w=PICK;02;w=LOADED;05;05;q=60,2500;F=440;du=1900" },

            { "cdrom", "CD-ROM: el disco del recorrido SCSI como CD en SCSI 2, cargar de el y no poder grabar", false, true,
              "06;1b;s=CHANGE STORAGE;23;s=SCSI 2;23;w=COMPLETED;"
              "1a;c=LA 440;23;w=PICK;02;w=LOADED;05;05;q=60,2500;F=440;du=1900;"
              "06;0f;s=SAVE INSTRUMENT;23;23;w=DISK TYPE ERROR" },

            { "disktrack", "Audio Tracks en disco SCSI (CONFIGURE AUDIO TRACKS = SCSI): 20 s grabados y reproducidos", true, false,
              "06;1b;s=FORMAT SCSI;23;e=COPY OS;21;w=COMPLETED;"
              "06;1b;s=CONFIGURE AUDIO;23;0a;c=REC=SCSI;23;23;23;0a;c=SCSI 0;23;0a;c=30000;23;r=3000;w=CONFIGURE AUDIO TRACKS;"
              "05;05;15;r=500;i=440;a=0;a=0;r=300;x=03,1d;r=20000;17;w=008 BARS - KEEP TRACK;23;r=3000;i=0;"
              "1d;r=300;o=1500,440;G=0.1;r=8000;o=1500,440;G=0.1;r=5000;o=1500,440;G=0.1;17" },   // (mas que los 1166 bloques de bufer)

            { "midi", "MIDI IN: notas del controlador antes y despues de reiniciar la maquina (POWER / Reiniciar)", false, false,
              "1a;0a;23;02;w=LOADED;05;05;mq=60,800;pk=0.01;r=60000;mq=62,300;RB;1a;0a;23;02;w=LOADED;05;05;mq=60,800;pk=0.01;mq=64,800;pk=0.01" },

            { "patch", "Patch Select: los dos botones (pines PB10/PB11) cambian la capa que suena", false, false,
              "1a;0a;23;02;w=LOADED;05;0f;fr=PATCH=;c=OO PATCH;pt=0,1;c=*O PATCH;pt=1,1;c=** PATCH;pt=0,0;c=O* PATCH;pt=1,0;c=OO PATCH" },

            { "scsios", "SCSI: FORMAT SCSI DRIVE con COPY OS TO SCSI DRIVE y las carpetas por defecto", true, false,
              "06;1b;s=FORMAT SCSI;23;e=COPY OS;23;w=INSERT MASTER;23;w=DEFAULT DIRS;23;w=FORMAT SCSI DRIVE;"
              "1a;s=SOUNDS;s=BANKS" },

            { "hdboot", "SCSI: arranque del sistema desde el disco duro, sin disquete", false, false,
              "c=FILE;1a;s=SOUNDS;23;r=2000;" XS10_SAMPLE_SINE "q=60,2500;F=440", true },
        };
        return list;
    }
}
