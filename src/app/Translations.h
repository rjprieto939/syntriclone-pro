#pragma once
#include <JuceHeader.h>

namespace syntri
{
    /** Traduccion al espanol de los textos de los dialogos integrados de JUCE
        (dispositivos de audio, gestor de plugins, selector de archivos). */
    inline void installSpanishTranslations()
    {
        static const char* text = R"TXT(language: Espanol
countries: es mx ar co cl pe ve pr us

"(no audio input channels found)" = "(no se encontraron canales de entrada)"
"(no audio output channels found)" = "(no se encontraron canales de salida)"
"Active MIDI inputs:" = "Entradas MIDI activas:"
"Active input channels:" = "Canales de entrada activos:"
"Active output channels:" = "Canales de salida activos:"
"Are you sure you want to overwrite it?" = "Deseas sobrescribirlo?"
"Audio buffer size:" = "Tamano del buffer:"
"Audio device type:" = "Tipo de dispositivo:"
"Cancel" = "Cancelar"
"Category" = "Categoria"
"Choose" = "Elegir"
"Clear list" = "Vaciar la lista"
"Control Panel" = "Panel de control"
"Couldn't create the folder!" = "No se pudo crear la carpeta"
"Create Folder" = "Crear carpeta"
"Deactivated after failing to initialise correctly" = "Desactivado por no inicializarse correctamente"
"Description" = "Descripcion"
"Desktop" = "Escritorio"
"Device:" = "Dispositivo:"
"Documents" = "Documentos"
"Error when trying to open audio device!" = "Error al abrir el dispositivo de audio"
"File already exists" = "El archivo ya existe"
"Format" = "Formato"
"Go up to parent directory" = "Subir a la carpeta superior"
"Hard Drive" = "Disco duro"
"Home folder" = "Carpeta personal"
"Input:" = "Entrada:"
"MIDI Output:" = "Salida MIDI:"
"Manufacturer" = "Fabricante"
"Music" = "Musica"
"Name" = "Nombre"
"New Folder" = "Nueva carpeta"
"No MIDI inputs available" = "No hay entradas MIDI"
"OK" = "Aceptar"
"Open" = "Abrir"
"Opens the device's own control panel" = "Abre el panel de control del dispositivo"
"Options..." = "Opciones..."
"Output:" = "Salida:"
"Overwrite" = "Sobrescribir"
"Pictures" = "Imagenes"
"Plays a test tone" = "Reproduce un tono de prueba"
"Please enter the name for the folder" = "Escribe el nombre de la carpeta"
"Plugin Scanning" = "Escaneo de plugins"
"Remove all XFMTX plug-ins" = "Quitar todos los plugins XFMTX"
"Remove any plug-ins whose files no longer exist" = "Quitar los plugins cuyos archivos ya no existen"
"Remove plug-in from list" = "Quitar plugin de la lista"
"Remove selected plug-in from list" = "Quitar el plugin seleccionado de la lista"
"Reset Device" = "Reiniciar dispositivo"
"Sample rate:" = "Frecuencia de muestreo:"
"Save" = "Guardar"
"Scan complete" = "Escaneo completado"
"Scan for new or updated XFMTX plug-ins" = "Escanear plugins XFMTX nuevos o actualizados"
"Scan" = "Escanear"
"Scanning for plug-ins..." = "Escaneando plugins..."
"Searching for all possible plug-in files..." = "Buscando archivos de plugins..."
"Select folders to scan..." = "Elegir carpetas a escanear..."
"Show advanced settings..." = "Opciones avanzadas..."
"Show folder containing plug-in" = "Mostrar la carpeta del plugin"
"Show folder containing selected plug-in" = "Mostrar la carpeta del plugin seleccionado"
"Test" = "Probar"
"Testing" = "Probando"
"The following files appeared to be plugin files, but failed to load correctly" = "Estos archivos parecian plugins pero no se pudieron cargar"
"The following files encountered fatal errors during validation" = "Estos archivos produjeron errores graves al validarlos"
"There's already a file called: FLNM" = "Ya existe un archivo llamado: FLNM"
"file:" = "archivo:"
"none" = "ninguno"
)TXT";
        juce::LocalisedStrings::setCurrentMappings (new juce::LocalisedStrings (juce::String::fromUTF8 (text), false));
    }
}
