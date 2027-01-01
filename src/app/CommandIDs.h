#pragma once

namespace syntri::cmd
{
    enum : int
    {
        // Archivo
        fileNew = 0x1000, fileOpen, fileSave, fileSaveAs, fileClose, fileExit, fileOpenAppend, fileRevert,

        // Transporte
        transportPlay = 0x2000, transportStop, transportPause, transportRecord, transportLoop,
        transportGotoStart, transportGotoEnd, transportRewind, transportForward, transportPlayToEnd,

        // Vista
        viewToggleMode = 0x3000, viewWaveform, viewMultitrack, viewSpectral, viewZoomIn, viewZoomOut,
        viewZoomFull, viewZoomSelection, viewZoomVIn, viewZoomVOut, viewZoomVReset, viewCreate, viewXtraker, viewAsr, viewXs12, viewMpc, viewXs81, viewXs50, viewXs01, viewKing, viewBack, viewRom0, viewRom1, viewRom2, viewRom3, viewRom4, viewRom5, viewRom6, viewRom7, viewRom8, viewRom9, viewRom10, viewRom11, viewTape, viewConsole,

        // Edicion
        editUndo = 0x4000, editRedo, editCut, editCopy, editPaste, editMixPaste, editPasteNew, editDelete,
        editTrim, editSelectAll, editSelectNone, editSelectVisible, editAddMarker, editClearMarkers,
        editNextMarker, editPrevMarker, editConvertSampleType,

        // Transformaciones basicas
        fxSilence = 0x5000, fxInvert, fxReverse, fxNormalize, fxFadeIn, fxFadeOut, fxAmplify,
        fxNoiseReduction, fxParametricEQ, fxGraphicEQ, fxDynamics, fxHardLimit, fxDelay, fxEcho, fxReverb,
        fxChorus, fxFlanger, fxTimePitch, fxRepeatLast,
        fxChannelMixer, fxEnvelope, fxPanExpand, fxMultiTap, fxEchoChamber, fxFullReverb, fxPhaser, fxDynamicEQ,
        fxFFTFilter, fxNotch, fxScientific, fxClickPop, fxClipRestore, fxHiss, fxPitchBend, fxDoppler,
        fxBrainwave, fxConvolution, fxDistortion, fxVocoder,

        // Generar
        genTone = 0x6000, genNoise, genSilence, genDTMF, genMusic,

        // Multipista
        mtAddTrack = 0x7000, mtInsertAudio, mtMixdown, mtNewSession, mtOpenSession, mtSaveSession, mtAddBus,
        mtSaveSessionAs, mtRemoveTrack, mtSplitClip, mtDuplicateClip, mtBusMixer, mtEditClipInWave,
        mtShowVolEnv, mtShowPanEnv, mtEditEnv, mtSeparateStems, fxStemsFromWave, mtExportTracks,

        // Plugins
        pluginScan = 0x8000, pluginRack, pluginApplyToWave,

        // Opciones / ayuda
        optAudioSettings = 0x9000, optAbout, optShortcuts, optMidiMonitor, optSurfaceSim, optProcMonitor, optTuner, optMixAssistant, optManual
    };
}
