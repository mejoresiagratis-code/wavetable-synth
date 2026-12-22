; Instalador de Windows (Inno Setup 6). Se compila en GitHub Actions:
;   ISCC /DVersion=0.4.0 Installer\WavetableSynth.iss
#ifndef Version
  #error Falta la version: /DVersion=x.y.z
#endif
#define Name "Wavetable Synth"
#define Bundle "..\build\WavetableSynth_artefacts\Release\VST3\Wavetable Synth.vst3"

[Setup]
; El AppId no cambia nunca: así una versión nueva sustituye a la anterior.
AppId={{6E0B8B0A-5C0E-4B57-9D0B-2D6C1D9B7F41}
AppName={#Name}
AppVersion={#Version}
AppPublisher=Wavetable Synth Project
DefaultDirName={autopf}\{#Name}
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
; Nunca cierra FL Studio por su cuenta: si el plugin está en uso, avisa y deja reintentar.
CloseApplications=no
RestartApplications=no
UninstallDisplayName={#Name} (VST3)
OutputDir=..\dist
OutputBaseFilename=WavetableSynth-{#Version}-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Messages]
es.WelcomeLabel2=Se va a instalar [name/ver].%n%nCierra FL Studio antes de seguir. Tus presets y tus wavetables no se tocan.
en.WelcomeLabel2=This will install [name/ver].%n%nPlease close FL Studio first. Your presets and wavetables are not changed.
es.FinishedLabelNoIcons=Listo. Abre FL Studio, entra en Options > Manage plugins y pulsa "Find installed plugins".
en.FinishedLabelNoIcons=Done. Open FL Studio, go to Options > Manage plugins and click "Find installed plugins".

[Files]
Source: "{#Bundle}\*"; DestDir: "{commoncf64}\VST3\Wavetable Synth.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\Assets\Archivo-OFL.txt"; DestDir: "{app}"; Flags: ignoreversion
