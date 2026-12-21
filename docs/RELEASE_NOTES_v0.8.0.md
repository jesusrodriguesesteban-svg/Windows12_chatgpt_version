# Windows12_chatgpt_version — Build 08: The Installation Release

**Tag:** `v0.8.0`

## English

Build 08 preserves the existing x86-64 kernel, Limine 12.11.3, desktop, local `.W12` pages, and constrained EXR1 application dispatcher while adding the Setup-first Live ISO installation flow and persistence improvements.

- Added graphical Setup pages for language/region/keyboard, installation acknowledgement, license acceptance, disk selection, confirmation, progress, and restart.
- Added persistence for PT-BR/ABNT2 locale and region settings, local username, and offline preference.
- Added `FORMAT.EXR` as a validated built-in utility. It clears boot information and returns the live kernel to Setup; it does not securely erase disk contents.
- Retained FAT32 installation, ATA PIO, the W12PACK RAM cache, and double-buffered graphics.

**Validation:** the supplied host-side test suite passed in this environment after building the source. It uses RAM-backed ATA tests and ISO structure checks and does not test kernel boot. The Build 08 installation was tested successfully in VMware Workstation Pro using an IDE virtual disk; QEMU runtime has not been tested.

**Known limitations:** EDGRE serves local `.W12` pages only; there is no TCP/IP, DNS, HTTP, or Internet browsing. EXR1 is not an arbitrary native ELF loader. Installed-system boot is BIOS/MBR; UEFI applies to the Live ISO.

**Install and verify:** install to a new empty IDE virtual disk; Setup rewrites the MBR and creates a FAT32 partition. On Linux, run `sha256sum -c Windows12_chatgpt_version.iso.sha256`. On Windows PowerShell, compare `Get-FileHash .\Windows12_chatgpt_version.iso -Algorithm SHA256` with the supplied checksum file.

## Português (Brasil)

A Build 08 preserva o kernel x86-64 existente, Limine 12.11.3, desktop, páginas locais `.W12` e o despachador restrito de aplicativos EXR1, e adiciona o fluxo de instalação gráfica iniciado pelo Live ISO e melhorias de persistência.

- Inclui páginas gráficas do Setup para idioma/região/teclado, confirmação de instalação, licença, seleção de disco, progresso e reinicialização.
- Persiste idioma PT-BR, teclado ABNT2, região, nome de usuário local e preferência offline.
- Inclui `FORMAT.EXR`, utilitário integrado validado. Ele limpa informações de inicialização e retorna o kernel Live ao Setup; não apaga os dados do disco de forma segura.
- Mantém instalação FAT32, ATA PIO, cache W12PACK na RAM e gráficos com double buffering.

**Validação:** a suíte de testes host-side fornecida passou neste ambiente após a compilação. Ela usa testes ATA em RAM e verifica a estrutura do ISO, mas não testa a inicialização do kernel. A instalação da Build 08 foi testada com sucesso no VMware Workstation Pro usando um disco virtual IDE; o runtime no QEMU ainda não foi testado.

**Limitações:** o EDGRE exibe somente páginas locais `.W12`; não há TCP/IP, DNS, HTTP ou navegação na Internet. EXR1 não carrega ELF nativo arbitrário. O sistema instalado inicializa em BIOS/MBR; UEFI é somente para o Live ISO.

**Instalação e verificação:** instale em um disco IDE virtual novo e vazio; o Setup regrava o MBR e cria uma partição FAT32. No Linux, execute `sha256sum -c Windows12_chatgpt_version.iso.sha256`. No PowerShell, compare `Get-FileHash .\Windows12_chatgpt_version.iso -Algorithm SHA256` com o arquivo de checksum.

## Español

Build 08 conserva el kernel x86-64 existente, Limine 12.11.3, escritorio, páginas locales `.W12` y el despachador restringido de aplicaciones EXR1, y añade el flujo de instalación gráfica desde la ISO Live y mejoras de persistencia.

- Añade páginas gráficas de Setup para idioma/región/teclado, confirmación de instalación, licencia, selección de disco, progreso y reinicio.
- Guarda la configuración PT-BR/ABNT2 y región, el nombre de usuario local y la preferencia sin conexión.
- Añade `FORMAT.EXR` como utilidad integrada y validada. Limpia la información de arranque y vuelve a Setup desde el kernel Live; no borra los datos del disco de forma segura.
- Mantiene instalación FAT32, ATA PIO, caché W12PACK en RAM y gráficos con doble búfer.

**Validación:** la suite host-side incluida pasó en este entorno después de compilar el código. Usa pruebas ATA en RAM y comprobaciones de estructura ISO, pero no prueba el arranque del kernel. La instalación de Build 08 se probó correctamente en VMware Workstation Pro con un disco virtual IDE; el runtime en QEMU aún no se ha probado.

**Limitaciones:** EDGRE muestra únicamente páginas locales `.W12`; no hay TCP/IP, DNS, HTTP ni navegación por Internet. EXR1 no carga ejecutables ELF nativos arbitrarios. El sistema instalado arranca con BIOS/MBR; UEFI solo se admite para la ISO Live.

**Instalación y verificación:** instala en un disco IDE virtual nuevo y vacío; Setup reescribe el MBR y crea una partición FAT32. En Linux, ejecuta `sha256sum -c Windows12_chatgpt_version.iso.sha256`. En PowerShell, compara `Get-FileHash .\Windows12_chatgpt_version.iso -Algorithm SHA256` con el archivo de checksum.

## Release assets

- `Windows12_chatgpt_version.iso` — Build 08 Live ISO.
- `Windows12_chatgpt_version.iso.sha256` — SHA-256 calculated from that ISO.
- `Windows12_chatgpt_version_build08_source.zip` — supplied source archive. The repository tag also contains the source tree.

