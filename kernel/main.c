#include <stdint.h>
#include <stddef.h>
#include "w12_disk.h"
#include "w12_fat32.h"
#include "w12_pack.h"
#include "w12_apps.h"
#include "w12_setup.h"

/* Limine v12 framebuffer request. */
#define LIMINE_COMMON_MAGIC_1 0xc7b1dd30df4c8b88ULL
#define LIMINE_COMMON_MAGIC_2 0x0a82e883a194f07bULL
#define LIMINE_FRAMEBUFFER_REQUEST_ID { LIMINE_COMMON_MAGIC_1, LIMINE_COMMON_MAGIC_2, 0x9d5827dcd881dd75ULL, 0xa3148604f6fab11bULL }
#define LIMINE_BASE_REVISION_6 { 0xf9562b2d5c95a6c8ULL, 0x6a7b384944536bdcULL, 6 }
#define LIMINE_REQUESTS_START_MARKER { 0xf6b8f4b39de7d1aeULL, 0xfab91a6940fcb9cfULL, 0x785c6ed015d3e316ULL, 0x181e920a7852b9d9ULL }
#define LIMINE_REQUESTS_END_MARKER { 0xadc0e0531bb10d03ULL, 0x9572709f31764c62ULL }
#define LIMINE_FRAMEBUFFER_RGB 1
#define LIMINE_MODULE_REQUEST_ID { LIMINE_COMMON_MAGIC_1, LIMINE_COMMON_MAGIC_2, 0x3e7e279702be32afULL, 0xca1c4f3bd1280ceeULL }
#define LIMINE_EXECUTABLE_CMDLINE_REQUEST_ID { LIMINE_COMMON_MAGIC_1, LIMINE_COMMON_MAGIC_2, 0x4b161536e598651eULL, 0xb390ad4a2f1f303aULL }

struct limine_framebuffer {
    void *address;
    uint64_t width, height, pitch;
    uint16_t bpp;
    uint8_t memory_model;
    uint8_t red_mask_size, red_mask_shift;
    uint8_t green_mask_size, green_mask_shift;
    uint8_t blue_mask_size, blue_mask_shift;
    uint8_t unused[7];
    uint64_t edid_size;
    void *edid;
    uint64_t mode_count;
    void *modes;
    uint64_t upright_rotation;
};
struct limine_framebuffer_response {
    uint64_t revision;
    uint64_t framebuffer_count;
    struct limine_framebuffer **framebuffers;
};
struct limine_framebuffer_request {
    uint64_t id[4];
    uint64_t revision;
    struct limine_framebuffer_response *response;
};

struct limine_file { uint64_t revision; void *address; uint64_t size; char *path; char *string; uint32_t media_type; uint32_t unused; };
struct limine_module_response { uint64_t revision; uint64_t module_count; struct limine_file **modules; };
struct limine_module_request { uint64_t id[4]; uint64_t revision; struct limine_module_response *response; };
struct limine_cmdline_response { uint64_t revision; char *cmdline; };
struct limine_cmdline_request { uint64_t id[4]; uint64_t revision; struct limine_cmdline_response *response; };

__attribute__((used, section(".limine_requests_start"), aligned(8)))
static volatile uint64_t requests_start[] = LIMINE_REQUESTS_START_MARKER;
__attribute__((used, section(".limine_requests"), aligned(8)))
static volatile uint64_t base_revision[] = LIMINE_BASE_REVISION_6;
__attribute__((used, section(".limine_requests"), aligned(8)))
static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID, .revision = 0, .response = NULL
};
__attribute__((used, section(".limine_requests"), aligned(8)))
static volatile struct limine_module_request module_request = {
    .id = LIMINE_MODULE_REQUEST_ID, .revision = 0, .response = NULL
};
__attribute__((used, section(".limine_requests"), aligned(8)))
static volatile struct limine_cmdline_request cmdline_request = {
    .id = LIMINE_EXECUTABLE_CMDLINE_REQUEST_ID, .revision = 0, .response = NULL
};
__attribute__((used, section(".limine_requests_end"), aligned(8)))
static volatile uint64_t requests_end[] = LIMINE_REQUESTS_END_MARKER;

static struct limine_framebuffer *fb;
static uint32_t screen_w, screen_h;
static int ui_dirty = 1;
#define BACKBUFFER_MAX_WIDTH 1920U
#define BACKBUFFER_MAX_HEIGHT 1200U
static uint32_t backbuffer[BACKBUFFER_MAX_WIDTH * BACKBUFFER_MAX_HEIGHT];
static int backbuffer_enabled;
static int installer_mode;
static int installer_stage;
static int installer_language;
static int installer_keyboard;
static int installer_region;
static int installer_terms_accepted;
static int installer_data_acknowledged;
static int installer_format_confirmed;
static int oobe_mode;
static int oobe_stage;
static int oobe_privacy_local;
static char oobe_username[25] = "USER";
static char session_username[25] = "LOCAL SESSION USER";
static uint8_t installer_progress;
static char installer_progress_text[112] = "Waiting for installation...";

/* 5x7 font: ASCII 32..90. */
static const uint8_t font[59][5] = {
    {0,0,0,0,0},{0,0,0x5f,0,0},{0x03,0x00,0x03,0x00,0},{0x14,0x7f,0x14,0x7f,0x14},
    {0x24,0x2a,0x7f,0x2a,0x12},{0x23,0x13,0x08,0x64,0x62},{0x36,0x49,0x55,0x22,0x50},
    {0,0x05,0x03,0,0},{0x1c,0x22,0x41,0,0},{0,0x41,0x22,0x1c,0},{0x14,0x08,0x3e,0x08,0x14},
    {0x08,0x08,0x3e,0x08,0x08},{0,0x50,0x30,0,0},{0x08,0x08,0x08,0x08,0},{0,0x60,0x60,0,0},
    {0x20,0x10,0x08,0x04,0x02},{0x3e,0x51,0x49,0x45,0x3e},{0,0x42,0x7f,0x40,0},{0x62,0x51,0x49,0x49,0x46},
    {0x22,0x49,0x49,0x49,0x36},{0x18,0x14,0x12,0x7f,0x10},{0x2f,0x49,0x49,0x49,0x31},{0x3e,0x49,0x49,0x49,0x32},
    {0x01,0x71,0x09,0x05,0x03},{0x36,0x49,0x49,0x49,0x36},{0x26,0x49,0x49,0x49,0x3e},{0,0x36,0x36,0,0},
    {0,0x56,0x36,0,0},{0x08,0x14,0x22,0x41,0},{0x14,0x14,0x14,0x14,0x14},{0,0x41,0x22,0x14,0x08},
    {0x02,0x01,0x51,0x09,0x06},{0x32,0x49,0x79,0x41,0x3e},{0x7e,0x11,0x11,0x11,0x7e},{0x7f,0x49,0x49,0x49,0x36},
    {0x3e,0x41,0x41,0x41,0x22},{0x7f,0x41,0x41,0x22,0x1c},{0x7f,0x49,0x49,0x49,0x41},{0x7f,0x09,0x09,0x09,0x01},
    {0x3e,0x41,0x49,0x49,0x7a},{0x7f,0x08,0x08,0x08,0x7f},{0,0x41,0x7f,0x41,0},{0x20,0x40,0x41,0x3f,0x01},
    {0x7f,0x08,0x14,0x22,0x41},{0x7f,0x40,0x40,0x40,0x40},{0x7f,0x02,0x0c,0x02,0x7f},{0x7f,0x04,0x08,0x10,0x7f},
    {0x3e,0x41,0x41,0x41,0x3e},{0x7f,0x09,0x09,0x09,0x06},{0x3e,0x41,0x51,0x21,0x5e},{0x7f,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7f,0x01,0x01},{0x3f,0x40,0x40,0x40,0x3f},{0x1f,0x20,0x40,0x20,0x1f},
    {0x3f,0x40,0x38,0x40,0x3f},{0x63,0x14,0x08,0x14,0x63},{0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43}
};

static uint32_t channel(uint8_t value, uint8_t bits, uint8_t shift) {
    uint64_t maxv;
    if (!bits) return 0;
    maxv = bits >= 8 ? 255 : (((uint64_t)1 << bits) - 1);
    return (uint32_t)(((uint64_t)value * maxv / 255) << shift);
}
static uint32_t pack_rgb(uint8_t r, uint8_t g, uint8_t b) {
    return channel(r, fb->red_mask_size, fb->red_mask_shift) |
           channel(g, fb->green_mask_size, fb->green_mask_shift) |
           channel(b, fb->blue_mask_size, fb->blue_mask_shift);
}
static volatile uint32_t *pixel_ptr(int x, int y) {
    if (backbuffer_enabled)
        return (volatile uint32_t *)&backbuffer[(uint64_t)y * screen_w + (uint32_t)x];
    return (volatile uint32_t *)((uintptr_t)fb->address + (uint64_t)y * fb->pitch + (uint64_t)x * 4);
}
static void present_screen(void) {
    uint32_t y, x;
    if (!backbuffer_enabled) return;
    for (y = 0; y < screen_h; y++) {
        volatile uint32_t *dst = (volatile uint32_t *)((uintptr_t)fb->address + (uint64_t)y * fb->pitch);
        const uint32_t *src = backbuffer + (uint64_t)y * screen_w;
        for (x = 0; x < screen_w; x++) dst[x] = src[x];
    }
}
static void present_region(int x, int y, int width, int height) {
    int row, col;
    if (!backbuffer_enabled || width <= 0 || height <= 0) return;
    if (x < 0) { width += x; x = 0; }
    if (y < 0) { height += y; y = 0; }
    if (x + width > (int)screen_w) width = (int)screen_w - x;
    if (y + height > (int)screen_h) height = (int)screen_h - y;
    if (width <= 0 || height <= 0) return;
    for (row = y; row < y + height; row++) {
        volatile uint32_t *dst = (volatile uint32_t *)((uintptr_t)fb->address + (uint64_t)row * fb->pitch) + x;
        const uint32_t *src = backbuffer + (uint64_t)row * screen_w + (uint32_t)x;
        for (col = 0; col < width; col++) dst[col] = src[col];
    }
}
static int command_line_has(const char *needle) {
    const char *s;
    unsigned i, j;
    if (!cmdline_request.response || !cmdline_request.response->cmdline || !needle) return 0;
    s = cmdline_request.response->cmdline;
    for (i = 0; s[i]; i++) {
        for (j = 0; needle[j] && s[i+j] == needle[j]; j++) {}
        if (!needle[j] && (i == 0 || s[i-1] == ' ' || s[i-1] == '\t') &&
            (s[i+j] == 0 || s[i+j] == ' ' || s[i+j] == '\t')) return 1;
    }
    return 0;
}
static void rect(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    int xx, yy;
    uint32_t c;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)screen_w) w = (int)screen_w - x;
    if (y + h > (int)screen_h) h = (int)screen_h - y;
    if (w <= 0 || h <= 0) return;
    c = pack_rgb(r, g, b);
    for (yy = y; yy < y + h; yy++) {
        volatile uint32_t *row = pixel_ptr(x, yy);
        for (xx = 0; xx < w; xx++) row[xx] = c;
    }
}
static void outline(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    rect(x,y,w,2,r,g,b); rect(x,y+h-2,w,2,r,g,b); rect(x,y,2,h,r,g,b); rect(x+w-2,y,2,h,r,g,b);
}
static const uint8_t *glyph(char c) {
    unsigned char u = (unsigned char)c;
    if (u >= 'a' && u <= 'z') u = (unsigned char)(u - 'a' + 'A');
    if (u < 32 || u > 90) u = '?';
    return font[u - 32];
}
static const char *translate_ui(const char *s) {
    static const struct { const char *en; const char *pt; } dict[] = {
        {"START","INICIAR"},{"WINDOW ACTIVE","JANELA ATIVA"},{"WINDOWS12","WINDOWS12"},
        {"EDGRE APP STORE","LOJA DE APLICATIVOS EDGRE"},{"DOWNLOAD AN EXR PACKAGE, THEN INSTALL IT FROM DOWNLOADS.","BAIXE UM PACOTE EXR E INSTALE EM DOWNLOADS."},
        {"DOWNLOADING DOES NOT INSTALL THE APP.","BAIXAR NAO INSTALA O APLICATIVO."},{"DOWNLOAD MANAGER","GERENCIADOR DE DOWNLOADS"},
        {"INSTALL DOWNLOADED PACKAGES HERE.","INSTALE AQUI OS PACOTES BAIXADOS."},{"PACKAGES LIVE IN RAM UNTIL RESTART.","PACOTES FICAM NA RAM ATE REINICIAR."},
        {"THREE WINDOWS ARE BOUNCING ON THE DESKTOP.","TRES JANELAS ESTAO PULANDO NA AREA DE TRABALHO."},{"THE BOUNCE WINDOWS ARE STOPPED.","AS JANELAS ESTAO PARADAS."},
        {"TYPE STOP.W12 IN THE ADDRESS BAR TO STOP THEM.","DIGITE STOP.W12 NA BARRA DE ENDERECO PARA PARAR."},{"THE THREE BOUNCING WINDOWS HAVE STOPPED.","AS TRES JANELAS FORAM PARADAS."},
        {"ABOUT WINDOWS12","SOBRE O WINDOWS12"},{"WINDOWS12 CHATGPT VERSION - BUILD 08","VERSAO CHATGPT DO WINDOWS12 - BUILD 08"},
        {"WINDOWS12 CHATGPT VERSION - BUILD 08","VERSAO CHATGPT DO WINDOWS12 - BUILD 08"},{"KERNEL: X86-64 / LIMINE 12.11.3","KERNEL: X86-64 / LIMINE 12.11.3"},
        {"INPUT: POLLED PS/2 MOUSE + KEYBOARD","ENTRADA: MOUSE E TECLADO PS/2"},{"FILES: RAM VFS + EXR1 PACKAGES","ARQUIVOS: VFS RAM + PACOTES EXR1"},
        {"EDGRE: LOCAL W12 SITE ENGINE","EDGRE: NAVEGADOR LOCAL W12"},{"EDGRE HELP","AJUDA DO EDGRE"},
        {"TYPE WELCOME.W12, STORE.W12 OR DOWNLOADS.W12.","DIGITE WELCOME.W12, STORE.W12 OU DOWNLOADS.W12."},
        {"TYPE BOUNCE.W12 TO OPEN THREE WINDOWS.","DIGITE BOUNCE.W12 PARA ABRIR TRES JANELAS."},{"TYPE STOP.W12 TO STOP THE BOUNCE WINDOWS.","DIGITE STOP.W12 PARA PARAR AS JANELAS."},
        {"WELCOME TO WINDOWS12","BEM-VINDO AO WINDOWS12"},{"YOUR DESKTOP IS RUNNING.","SUA AREA DE TRABALHO ESTA PRONTA."},
        {"EDGRE LOCAL WEB ENGINE IS READY.","O NAVEGADOR LOCAL EDGRE ESTA PRONTO."},{"LOCAL W12 SITES - INTERNET NOT ENABLED YET.","SITES W12 LOCAIS - INTERNET AINDA NAO DISPONIVEL."},
        {"PAGE NOT FOUND - 404","PAGINA NAO ENCONTRADA - 404"},{"THIS W12 ADDRESS DOES NOT EXIST.","ESTE ENDERECO W12 NAO EXISTE."},{"TRY W12://WELCOME OR W12://STORE.","TENTE W12://WELCOME OU W12://STORE."},
        {"EDGRE  |  W12 LOCAL WEB","EDGRE  |  WEB LOCAL W12"},{"THIS PC  >  WINDOWS12","ESTE COMPUTADOR  >  WINDOWS12"},
        {"NAME","NOME"},{"TYPE / STATUS","TIPO / ESTADO"},{"INSTALLED","INSTALADO"},{"DOWNLOADED","BAIXADO"},{"W12 SITES AND SYSTEM EXR UTILITIES","SITES W12 E UTILITARIOS EXR DO SISTEMA"},
        {"TASK MANAGER","GERENCIADOR DE TAREFAS"},{"PROCESS","PROCESSO"},{"STATUS","ESTADO"},{"READY","PRONTO"},
        {"EDGRE","EDGRE"},{"FILE EXPLORER","EXPLORADOR DE ARQUIVOS"},{"RECYCLE BIN IS EMPTY.","A LIXEIRA ESTA VAZIA."},
        {"BOUNCE.W12 - 3 WINDOWS","BOUNCE.W12 - 3 JANELAS"},{"BOUNCING WINDOW","JANELA EM MOVIMENTO"},{"WINDOWS12 DEMO","DEMO DO WINDOWS12"},
        {"CLEANER VISUAL EFFECT","EFEITO VISUAL DO LIMPADOR"},{"RAM ONLY - NO HOST PROCESSES","SOMENTE RAM - SEM PROCESSOS DO HOST"},
        {"POWER","ENERGIA"},{"WHAT DO YOU WANT WINDOWS12 TO DO?","O QUE O WINDOWS12 DEVE FAZER?"},{"RESTART CLEARS SESSION RAM AND THE PRANK EFFECT.","REINICIAR LIMPA A RAM DA SESSAO E O EFEITO."},{"CLEANING SYSTEM...","LIMPANDO O SISTEMA..."},
        {"VISUAL CHAOS MODE ACTIVE.","MODO DE CAOS VISUAL ATIVO."},{"THIS EFFECT STAYS UNTIL WINDOWS12 RESTARTS.","ESTE EFEITO TERMINA AO REINICIAR O WINDOWS12."},{"NO HOST FILES OR SHARED FOLDERS ARE ACCESSED.",""},
        {"WINDOWS12 CHATGPT VERSION","WINDOWS12 CHATGPT VERSION"},{"STARTING SYSTEM","INICIANDO O SISTEMA"},{"WINDOWS12 IS RESTARTING","WINDOWS12 ESTA REINICIANDO"},
        {"WELCOME BACK","BEM-VINDO DE VOLTA"},{"LOCAL SESSION USER","USUARIO DA SESSAO LOCAL"},{"SIGN IN","ENTRAR"},
        {"WINDOWS12 IS SHUTTING DOWN","WINDOWS12 ESTA DESLIGANDO"},{"IT IS NOW SAFE TO CLOSE THIS VM.","AGORA E SEGURO FECHAR ESTA VM."},
        {"BASIC DEMO CALCULATOR","CALCULADORA BASICA"},{"TYPE WITH THE KEYBOARD. TEXT IS TEMPORARY.","DIGITE PELO TECLADO. O TEXTO E TEMPORARIO."},
        {"INSTALL WINDOWS12 TO DISK","INSTALAR WINDOWS12 NO DISCO"},{"DETECTED IDE / ATA DEVICE:","DISPOSITIVO IDE / ATA DETECTADO:"},{"CAPACITY:","CAPACIDADE:"},{"NOT DETECTED","NAO DETECTADO"},
        {"WINDOWS12 IS ALREADY INSTALLED ON THIS DISK.","O WINDOWS12 JA ESTA INSTALADO NESTE DISCO."},{"ATTACH AN IDE DISK TO THIS VM TO INSTALL.","CONECTE UM DISCO IDE A ESTA VM PARA INSTALAR."},
        {"FORMATS THE FIRST 1 GiB PARTITION AND REWRITES MBR.","FORMATA A PRIMEIRA PARTICAO DE 1 GIB E REGRAVA O MBR."},{"FINAL WARNING: PARTITION TABLE AND SYSTEM AREA WILL BE REPLACED.","AVISO: A TABELA DE PARTICOES E A AREA DO SISTEMA SERAO SUBSTITUIDAS."},
        {"BIOS BOOT: LIMINE 12.11.3 / FAT32","BOOT BIOS: LIMINE 12.11.3 / FAT32"},{"WINDOWS12 FORMAT UTILITY","UTILITARIO DE FORMATACAO WINDOWS12"},
        {"FORMAT.EXR - SYSTEM RECOVERY TOOL","FORMAT.EXR - RECUPERACAO DO SISTEMA"},{"DETECTED IDE / ATA DISK:","DISCO IDE / ATA DETECTADO:"},{"CLEAR THE IDE DISK MBR AND WINDOWS12 BOOT MARKERS.","LIMPA O MBR E OS MARCADORES DE BOOT DO WINDOWS12."},
        {"WINDOWS12 SETUP WILL OPEN ON THIS SAME DISK.","O SETUP DO WINDOWS12 SERA ABERTO NESTE DISCO."},{"ONE CONFIRMATION STARTS THE RESET.","UMA CONFIRMACAO INICIA A LIMPEZA."},{"CANCEL","CANCELAR"},{"CONFIRM ERASE AND OPEN SETUP","CONFIRMAR E ABRIR O SETUP"},
        {"RECYCLE BIN IS EMPTY.","A LIXEIRA ESTA VAZIA."},{"WINDOWS12 SETUP","INSTALACAO DO WINDOWS12"},{"FORMAT.EXR - SYSTEM UTILITY","FORMAT.EXR - UTILITARIO DO SISTEMA"},
        {"WINDOWS12_CHATGPT_VERSION  BUILD 08","WINDOWS12_CHATGPT_VERSION  BUILD 08"},{"WINDOWS12 INSTALLATION","INSTALACAO DO WINDOWS12"},
        {"WELCOME TO WINDOWS12 SETUP","BEM-VINDO AO INSTALADOR DO WINDOWS12"},{"SELECT YOUR LANGUAGE AND KEYBOARD LAYOUT.","SELECIONE IDIOMA, REGIAO E TECLADO."},
        {"LICENSE TERMS","TERMOS DE LICENCA"},{"WINDOWS12 IS AN INDEPENDENT HOBBY OPERATING SYSTEM.","WINDOWS12 E UM SISTEMA OPERACIONAL INDEPENDENTE DE HOBBY."},
        {"NO MICROSOFT LICENSE OR PRODUCT KEY IS INCLUDED.","ESTA BUILD NAO INCLUI LICENCA OU CHAVE DA MICROSOFT."},{"BY CONTINUING, YOU AGREE TO INSTALL THIS BUILD.","AO CONTINUAR, VOCE CONCORDA COM ESTA INSTALACAO."},
        {"I ACCEPT THE WINDOWS12 TERMS","ACEITO OS TERMOS DO WINDOWS12"},{"WHERE DO YOU WANT TO INSTALL WINDOWS12?","ONDE DESEJA INSTALAR O WINDOWS12?"},
        {"DRIVE 0: VMWARE VIRTUAL IDE HARD DRIVE","UNIDADE 0: DISCO IDE VIRTUAL DO VMWARE"},{"MIB","MIB"},{"NO IDE / ATA DISK DETECTED","NENHUM DISCO IDE / ATA DETECTADO"},
        {"ATTACH A VIRTUAL IDE DISK AND RESTART SETUP.","CONECTE UM DISCO IDE VIRTUAL E REINICIE O SETUP."},{"FORMAT SELECTED DISK (ALL DATA WILL BE ERASED)","FORMATAR DISCO SELECIONADO (TODOS OS DADOS SERAO APAGADOS)"},
        {"THE INSTALLER CREATES A FAT32 SYSTEM PARTITION.","O INSTALADOR CRIA UMA PARTICAO FAT32 DO SISTEMA."},{"READY TO INSTALL WINDOWS12","PRONTO PARA INSTALAR O WINDOWS12"},
        {"THE SELECTED IDE DISK WILL BE REPARTITIONED.","O DISCO IDE SELECIONADO SERA REPARTICIONADO."},{"THE EXISTING PARTITION TABLE AND FILES WILL BE REPLACED.","A TABELA DE PARTICOES E OS ARQUIVOS EXISTENTES SERAO SUBSTITUIDOS."},
        {"INSTALLING WINDOWS12","INSTALANDO WINDOWS12"},{"DO NOT POWER OFF THE VIRTUAL MACHINE.","NAO DESLIGUE A MAQUINA VIRTUAL."},{"WINDOWS12 INSTALLATION COMPLETE!","INSTALACAO DO WINDOWS12 CONCLUIDA!"},
        {"REMOVE THE INSTALLATION ISO FROM THE VM.","REMOVA A ISO DE INSTALACAO DA VM."},{"THEN RESTART AND BOOT FROM THE VIRTUAL HARD DISK.","REINICIE E INICIE PELO DISCO RIGIDO VIRTUAL."},{"THE NEXT BOOT SHOULD OPEN THE WINDOWS12 DESKTOP.","NA PROXIMA INICIALIZACAO, O DESKTOP SERA ABERTO."},
        {"LANGUAGE AND REGION","IDIOMA E REGIAO"},{"REGION: UNITED STATES","REGIAO: ESTADOS UNIDOS"},{"REGION: BRAZIL","REGIAO: BRASIL"},{"REGION: UNITED STATES","REGIAO: ESTADOS UNIDOS"},
        {"KEYBOARD: US","TECLADO: US"},{"KEYBOARD: PORTUGUESE - ABNT2","TECLADO: PORTUGUES - ABNT2"},{"INSTALL NOW","INSTALAR AGORA"},{"TRY LIVE MODE","TESTAR MODO LIVE"},
        {"CHOOSE WHAT TO INSTALL","ESCOLHA O QUE INSTALAR"},{"INSTALL WINDOWS12 ONLY (CLEAN INSTALL)","INSTALAR SOMENTE O WINDOWS12 (INSTALACAO LIMPA)"},
        {"I UNDERSTAND THAT ALL DATA ON THE SELECTED DISK WILL BE ERASED.","ENTENDO QUE TODOS OS DADOS DO DISCO SELECIONADO SERAO APAGADOS."},
        {"CONTINUE","CONTINUAR"},{"ACCEPT LICENSE TERMS","ACEITAR OS TERMOS DE LICENCA"},{"SELECT A DRIVE OR PARTITION","SELECIONE UM DISCO OU PARTICAO"},
        {"FORMAT SELECTED DRIVE","FORMATAR A UNIDADE SELECIONADA"},{"NEXT","AVANCAR"},{"BACK","VOLTAR"},{"INSTALL","INSTALAR"},{"READY TO INSTALL","PRONTO PARA INSTALAR"},
        {"INSTALLATION SUMMARY","RESUMO DA INSTALACAO"},{"LANGUAGE:","IDIOMA:"},{"REGION:","REGIAO:"},{"KEYBOARD:","TECLADO:"},{"INSTALL TARGET:","DESTINO DA INSTALACAO:"},{"FILESYSTEM: FAT32","SISTEMA DE ARQUIVOS: FAT32"},
        {"WINDOWS12 FIRST START","PRIMEIRA INICIALIZACAO DO WINDOWS12"},{"WELCOME TO YOUR WINDOWS12 PC","BEM-VINDO AO SEU WINDOWS12"},{"CONFIRM YOUR LANGUAGE AND KEYBOARD.","CONFIRME O IDIOMA E O TECLADO."},
        {"CREATE YOUR LOCAL USER","CRIE SEU USUARIO LOCAL"},{"USER NAME:","NOME DO USUARIO:"},{"TYPE A NAME USING THE KEYBOARD.","DIGITE UM NOME PELO TECLADO."},
        {"PRIVACY AND SYSTEM OPTIONS","PRIVACIDADE E OPCOES DO SISTEMA"},{"KEEP THIS SYSTEM LOCAL AND OFFLINE.","MANTER ESTE SISTEMA LOCAL E OFFLINE."},{"START USING WINDOWS12","COMECAR A USAR O WINDOWS12"},
        {"YOUR WINDOWS12 IS READY.","SEU WINDOWS12 ESTA PRONTO."},{"FINISH","CONCLUIR"},{"SAVING LANGUAGE AND KEYBOARD SETTINGS...","SALVANDO IDIOMA E TECLADO..."},
        {"PREPARING MBR AND FAT32 BOOT SECTORS...","PREPARANDO MBR E SETORES DE BOOT FAT32..."},{"INITIALIZING FAT32 ALLOCATION TABLES...","INICIALIZANDO TABELAS FAT32..."},
        {"INITIALIZING ROOT DIRECTORY...","INICIALIZANDO DIRETORIO RAIZ..."},{"FAT32 VOLUME READY.","VOLUME FAT32 PRONTO."},{"PREPARING SELECTED IDE DISK...","PREPARANDO DISCO IDE SELECIONADO..."},
        {"CREATING WINDOWS12 DIRECTORIES...","CRIANDO DIRETORIOS DO WINDOWS12..."},{"COPYING WINDOWS12 KERNEL...","COPIANDO KERNEL DO WINDOWS12..."},
        {"COPYING W12PACK.DAT CACHE...","COPIANDO CACHE W12PACK.DAT..."},{"INSTALLATION COMPLETE. REMOVE THE ISO AND RESTART THE VM.","INSTALACAO CONCLUIDA. REMOVA A ISO E REINICIE A VM."},
        {"NO SUPPORTED ATA/IDE DISK FOUND. ADD AN IDE DISK TO THIS VM.","NENHUM DISCO ATA/IDE COMPATIVEL. ADICIONE UM DISCO IDE A ESTA VM."},
        {"ATA DISK DETECTED. INSTALLATION WILL ERASE THIS VIRTUAL DISK.","DISCO ATA DETECTADO. A INSTALACAO APAGARA ESTE DISCO VIRTUAL."},
        {"ATA DISK DETECTED; INSTALL USES A 1 GiB FAT32 SYSTEM PARTITION.","DISCO ATA DETECTADO; A INSTALACAO USA UMA PARTICAO FAT32 DE 1 GIB."},
        {"FAT32 FORMAT FAILED. CHECK IDE DISK/CONTROLLER.","FALHA AO FORMATAR FAT32. VERIFIQUE O DISCO/CONTROLADOR IDE."},
        {"DIRECTORY CREATION FAILED.","FALHA AO CRIAR DIRETORIOS."},{"KERNEL PACKAGE IS UNAVAILABLE.","PACOTE DO KERNEL INDISPONIVEL."},{"KERNEL COPY FAILED.","FALHA AO COPIAR O KERNEL."},
        {"LIVE PACKAGE CACHE IS UNAVAILABLE.","CACHE DE PACOTES LIVE INDISPONIVEL."},{"W12PACK COPY FAILED.","FALHA AO COPIAR W12PACK."},{"LIMINE BIOS INSTALLATION FAILED.","FALHA AO INSTALAR O LIMINE BIOS."},
        {"ENGLISH - UNITED STATES","INGLES - ESTADOS UNIDOS"},{"PORTUGUESE - BRAZIL","PORTUGUES - BRASIL"},
        {"SELECT YOUR LANGUAGE, REGION AND KEYBOARD.","SELECIONE IDIOMA, REGIAO E TECLADO."},
        {"FORMAT SELECTED DRIVE (ALL DATA WILL BE ERASED)","FORMATAR A UNIDADE SELECIONADA (TODOS OS DADOS SERAO APAGADOS)"},
        {"RUNNING UNTIL RESTART","EM EXECUCAO ATE REINICIAR"},{"URL","ENDERECO"},
        {"This installs a fresh Windows12 system on the selected IDE disk.","Isto instala um novo Windows12 no disco IDE selecionado."},
        {"THIS BUILD DOES NOT INCLUDE A MICROSOFT LICENSE OR PRODUCT KEY.","ESTA VERSAO NAO INCLUI LICENCA OU CHAVE DE PRODUTO DA MICROSOFT."},
        {"THE SOURCE AND THIRD-PARTY NOTICES ARE INCLUDED WITH THIS BUILD.","O CODIGO-FONTE E OS AVISOS DE TERCEIROS ESTAO INCLUIDOS NESTA VERSAO."},
        {"I ACCEPT THE WINDOWS12 TERMS","ACEITO OS TERMOS DO WINDOWS12"},
        {"FAT32 SYSTEM PARTITION - FIRST 1 GIB","PARTICAO FAT32 DO SISTEMA - PRIMEIRO 1 GIB"},
        {"THE SELECTED DISK WILL BE REPARTITIONED.","O DISCO SELECIONADO SERA REPARTICIONADO."},
        {"THE NEXT BOOT WILL OPEN WINDOWS12 FIRST START.","A PROXIMA INICIALIZACAO ABRIRA A CONFIGURACAO INICIAL."},
        {"YOUR USER PROFILE WILL BE STORED ON THIS VIRTUAL DISK.","SEU PERFIL SERA SALVO NESTE DISCO VIRTUAL."},
        {"THE DESKTOP AND APPS ARE READY TO USE.","A AREA DE TRABALHO E OS APLICATIVOS ESTAO PRONTOS."},
        {"PS2 MOUSE OK","MOUSE PS2 OK"},{"MOUSE CHECK","VERIFIQUE O MOUSE"},
        {"EDGRE BROWSER","NAVEGADOR EDGRE"},{"APP STORE","LOJA DE APPS"},{"DOWNLOADS","DOWNLOADS"},
        {"CALCULATOR","CALCULADORA"},{"NOTEPAD","BLOCO DE NOTAS"},{"LOG OFF","SAIR"},
        {"URL","ENDERECO"},{"GO","IR"},{"OPEN APP STORE","ABRIR LOJA DE APPS"},{"OPEN DOWNLOADS","ABRIR DOWNLOADS"},
        {"CALCULATOR DOWNLOADED","CALCULADORA BAIXADA"},{"DOWNLOAD CALCULATOR.EXR","BAIXAR CALCULADORA.EXR"},
        {"NOTEPAD DOWNLOADED","BLOCO DE NOTAS BAIXADO"},{"DOWNLOAD NOTEPAD.EXR","BAIXAR BLOCO DE NOTAS.EXR"},
        {"LIMPADOR DOWNLOADED","LIMPADOR BAIXADO"},{"DOWNLOAD LIMPADOR DE VIRUS 100% CONFIAVEL","BAIXAR LIMPADOR DE VIRUS 100% CONFIAVEL"},
        {"INSTALL","INSTALAR"},{"NOT DOWNLOADED","NAO BAIXADO"},{"AVAILABLE","DISPONIVEL"},{"MISSING","AUSENTE"},
        {"THIS PC  >  WINDOWS12","ESTE COMPUTADOR  >  WINDOWS12"},{"W12 SITE","SITE W12"},{"EXR PACKAGE","PACOTE EXR"},{"SYSTEM UTILITY","UTILITARIO DO SISTEMA"},
        {"TASK MANAGER","GERENCIADOR DE TAREFAS"},{"PROCESS","PROCESSO"},{"READY","PRONTO"},{"FILE EXPLORER","EXPLORADOR DE ARQUIVOS"},
        {"NOT INSTALLED","NAO INSTALADO"},{"RUNNING","EM EXECUCAO"},{"STOPPED","PARADO"},{"NOT RUNNING","NAO ESTA EM EXECUCAO"},
        {"BOUNCE.W12 - 3 WINDOWS","BOUNCE.W12 - 3 JANELAS"},{"CLEANER VISUAL EFFECT","EFEITO VISUAL DO LIMPADOR"},
        {"END BOUNCE WINDOWS","ENCERRAR JANELAS BOUNCE"},{"RAM ONLY - NO HOST PROCESSES","SOMENTE RAM - SEM PROCESSOS EXTERNOS"},
        {"POWER OPTIONS","OPCOES DE ENERGIA"},{"RESTART WINDOWS12","REINICIAR WINDOWS12"},{"SHUT DOWN WINDOWS12","DESLIGAR WINDOWS12"},
        {"WINDOWS12 BUILD 08 - X86-64","WINDOWS12 BUILD 08 - X86-64"},{"WINDOWS12_CHATGPT_VERSION  BUILD 08","WINDOWS12_CHATGPT_VERSION  BUILD 08"},
        {"NO IDE DISK","NENHUM DISCO IDE"},{"NO IDE DISK DETECTED","NENHUM DISCO IDE DETECTADO"},
        {"INSTALL WINDOWS12 ONLY (CLEAN INSTALL)","INSTALAR SOMENTE WINDOWS12 (INSTALACAO LIMPA)"},
        {"DO NOT POWER OFF THE VIRTUAL MACHINE.","NAO DESLIGUE A MAQUINA VIRTUAL."},
        {"THE SELECTED DISK WILL BE REPARTITIONED.","O DISCO SELECIONADO SERA REPARTICIONADO."},
        {"LANGUAGE: PORTUGUESE (BRAZIL)","IDIOMA: PORTUGUES (BRASIL)"},{"LANGUAGE: ENGLISH (UNITED STATES)","IDIOMA: INGLES (ESTADOS UNIDOS)"},
        {"USER:","USUARIO:"},{"YOUR WINDOWS12 IS READY.","SEU WINDOWS12 ESTA PRONTO."},
        {"WINDOWS12 FIRST START","PRIMEIRA CONFIGURACAO DO WINDOWS12"},{"WINDOWS12 CHATGPT VERSION","WINDOWS12 CHATGPT VERSION"},
        {"NO IDE/ATA DISK DETECTED.","NENHUM DISCO IDE/ATA DETECTADO."},
        {"ATA disk is unavailable.","O DISCO ATA NAO ESTA DISPONIVEL."},
        {"Install failed: no ATA disk detected.","Falha na instalacao: nenhum disco ATA detectado."},
        {"Install failed: disk needs at least 64 MiB.","Falha na instalacao: o disco precisa ter pelo menos 64 MiB."},
        {"Could not save language settings.","Nao foi possivel salvar as configuracoes de idioma."},
        {"Could not write Limine configuration.","Nao foi possivel gravar a configuracao do Limine."},
        {"Copy failed: FORMAT.EXR","Falha ao copiar: FORMAT.EXR"},
        {"FORMAT.EXR package is unavailable or invalid.","O pacote FORMAT.EXR esta indisponivel ou invalido."},
        {"Ready to clear Windows12 boot markers.","Pronto para limpar os marcadores de inicializacao do Windows12."},
        {"Could not clear the Windows12 volume boot marker.","Nao foi possivel limpar o marcador de boot do volume Windows12."},
        {"Could not clear the backup Windows12 boot marker.","Nao foi possivel limpar o marcador de boot de backup do Windows12."},
        {"Could not clear the IDE disk MBR.","Nao foi possivel limpar o MBR do disco IDE."},
        {"Disk boot records cleared. Windows12 Setup is ready.","Registros de boot apagados. O instalador do Windows12 esta pronto."},
        {"No IDE/ATA disk detected.","Nenhum disco IDE/ATA detectado."},
        {"FORMAT.EXR - SYSTEM RECOVERY TOOL","FORMAT.EXR - FERRAMENTA DE RECUPERACAO"},
        {"W12 SITES AND SYSTEM EXR UTILITIES","SITES W12 E UTILITARIOS EXR DO SISTEMA"},
        {"EDGRE - W12 BROWSER","EDGRE - NAVEGADOR W12"},{"FILES - FILE EXPLORER","ARQUIVOS - EXPLORADOR DE ARQUIVOS"},
        {"RECYCLE BIN","LIXEIRA"},{"CALCULATOR.EXR","CALCULADORA.EXR"},{"NOTEPAD.EXR","BLOCO DE NOTAS.EXR"},
        {"DOWNLOAD MANAGER","GERENCIADOR DE DOWNLOADS"},{"FORMAT.EXR - SYSTEM UTILITY","FORMAT.EXR - UTILITARIO DO SISTEMA"},
        {"BOUNCING WINDOW","JANELA PULANDO"},{"WINDOWS12 DEMO","DEMONSTRACAO WINDOWS12"},
        {"CLEANING SYSTEM...","LIMPANDO O SISTEMA..."},{"VISUAL CHAOS MODE ACTIVE.","MODO DE CAOS VISUAL ATIVO."},
        {"THIS EFFECT STAYS UNTIL WINDOWS12 RESTARTS.","ESTE EFEITO TERMINA QUANDO O WINDOWS12 REINICIAR."},
        {"NO HOST FILES OR SHARED FOLDERS ARE ACCESSED.","EFEITO VISUAL LIMITADO AO WINDOWS12."},
        {"THE THREE BOUNCING WINDOWS HAVE STOPPED.","AS TRES JANELAS PULANDO FORAM PARADAS."},
        {"CONTINUE TO CONFIRM","CONTINUAR PARA CONFIRMAR"},{"ERASE DISK AND INSTALL WINDOWS12","APAGAR DISCO E INSTALAR WINDOWS12"},
        {"LIMPADOR CONFIAVEL","LIMPADOR CONFIAVEL"},{"OPEN BOUNCE AGAIN","ABRIR BOUNCE NOVAMENTE"},
        {"TYPE WELCOME.W12, STORE.W12 OR DOWNLOADS.W12.","DIGITE WELCOME.W12, STORE.W12 OU DOWNLOADS.W12."},
        {"TYPE BOUNCE.W12 TO OPEN THREE WINDOWS.","DIGITE BOUNCE.W12 PARA ABRIR TRES JANELAS."},
        {"TYPE STOP.W12 TO STOP THE BOUNCE WINDOWS.","DIGITE STOP.W12 PARA PARAR AS JANELAS PULANDO."},
        {"THIS W12 ADDRESS DOES NOT EXIST.","ESTE ENDERECO W12 NAO EXISTE."},
        {"TRY W12://WELCOME OR W12://STORE.","TENTE W12://WELCOME OU W12://STORE."},
        {"ATA disk detected. Installation will erase this virtual disk.","Disco ATA detectado. A instalacao apagara este disco virtual."},
        {"ATA disk detected; install uses a 1 GiB FAT32 system partition.","Disco ATA detectado; a instalacao usa uma particao FAT32 de 1 GiB."},
        {"Existing Windows12 installation detected.","Instalacao existente do Windows12 detectada."},
        {"No ATA disk","Nenhum disco ATA"},{"No ATA disk detected","Nenhum disco ATA detectado"},
        {"No supported ATA/IDE disk found. Add an IDE disk to this VM.","Nenhum disco ATA/IDE compativel. Adicione um disco IDE a esta VM."},
        {"Directory creation failed.","Falha ao criar diretorios."},
        {"FAT32 format failed. Check IDE disk/controller.","Falha ao formatar FAT32. Verifique o disco/controlador IDE."},
        {"Kernel package is unavailable.","O pacote do kernel nao esta disponivel."},
        {"Kernel copy failed.","Falha ao copiar o kernel."},
        {"Live package cache is unavailable.","O cache de pacotes Live nao esta disponivel."},
        {"W12PACK copy failed.","Falha ao copiar W12PACK."},
        {"Limine BIOS installation failed.","Falha ao instalar o Limine BIOS."},
        {"Could not write Limine configuration.","Nao foi possivel gravar a configuracao do Limine."},
        {"Install failed: no ATA disk detected.","Falha na instalacao: nenhum disco ATA detectado."},
        {"Install failed: disk needs at least 64 MiB.","Falha na instalacao: o disco precisa ter pelo menos 64 MiB."},
        {"Saving language and keyboard settings...","Salvando idioma e teclado..."},
        {"Preparing selected IDE disk...","Preparando disco IDE selecionado..."},
        {"Creating Windows12 directories...","Criando diretorios do Windows12..."},
        {"Copying Windows12 kernel...","Copiando kernel do Windows12..."},
        {"Copying W12PACK.DAT cache...","Copiando cache W12PACK.DAT..."},
        {"Copying Limine BIOS stage...","Copiando etapa BIOS do Limine..."},
        {"Copying UEFI boot application...","Copiando aplicativo de boot UEFI..."},
        {"Copying system documentation...","Copiando documentacao do sistema..."},
        {"Copying W12 home page...","Copiando pagina inicial W12..."},
        {"Copying W12 about page...","Copiando pagina Sobre W12..."},
        {"Copying W12 documentation...","Copiando documentacao W12..."},
        {"Copying W12 welcome page...","Copiando pagina de boas-vindas W12..."},
        {"Copying W12 store page...","Copiando pagina da loja W12..."},
        {"Copying W12 downloads page...","Copiando pagina de downloads W12..."},
        {"Copying W12 bounce page...","Copiando pagina Bounce W12..."},
        {"Copying W12 stop page...","Copiando pagina Stop W12..."},
        {"Copying Setup application...","Copiando aplicativo Setup..."},
        {"Copying Calculator application...","Copiando Calculadora..."},
        {"Copying Notepad application...","Copiando Bloco de Notas..."},
        {"Copying Cleaner application...","Copiando Limpador..."},
        {"Copying Setup format utility...","Copiando utilitario de formatacao..."},
        {"Installing format utility...","Instalando utilitario de formatacao..."},
        {"Writing installed Limine configuration...","Gravando configuracao instalada do Limine..."},
        {"Installing Limine BIOS boot stages...","Instalando etapas de boot BIOS do Limine..."},
        {"Installation complete. Remove the ISO and restart the VM.","Instalacao concluida. Remova a ISO e reinicie a VM."},
        {"No IDE/ATA disk detected.","Nenhum disco IDE/ATA detectado."},
        {"Copy failed: FORMAT.EXR","Falha ao copiar: FORMAT.EXR"}
    };
    unsigned i;
    if (!installer_language || !s) return s;
    if (s[0]=='C' && s[1]=='o' && s[2]=='p' && s[3]=='y' && s[4]==' ' && s[5]=='f' && s[6]=='a' && s[7]=='i' && s[8]=='l' && s[9]=='e' && s[10]=='d' && s[11]==':')
        return "Falha ao copiar um arquivo do pacote.";
    for (i=0;i<sizeof(dict)/sizeof(dict[0]);i++) {
        unsigned j=0;
        while (s[j] && dict[i].en[j] && s[j]==dict[i].en[j]) j++;
        if (!s[j] && !dict[i].en[j]) return dict[i].pt;
    }
    return s;
}
static void draw_text(int x, int y, const char *s, int scale, uint8_t r, uint8_t g, uint8_t b) {
    int ox = x;
    s = translate_ui(s);
    while (*s) {
        char c = *s++;
        int col, row;
        if (c == '\n') { y += 9 * scale; x = ox; continue; }
        if (c == ' ') { x += 6 * scale; continue; }
        {
            const uint8_t *bits = glyph(c);
            for (col = 0; col < 5; col++)
                for (row = 0; row < 7; row++)
                    if (bits[col] & (1U << row)) rect(x + col*scale, y + row*scale, scale, scale, r,g,b);
        }
        x += 6 * scale;
    }
}

/* Minimal PS/2 polling input: no interrupt table is required. */
static inline uint8_t inb(uint16_t port) {
    uint8_t value; __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port)); return value;
}
static inline void outb(uint16_t port, uint8_t value) {
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}
static void io_wait(void) { outb(0x80, 0); }
static int ps2_wait_write(void) {
    int i; for (i=0;i<100000;i++) if (!(inb(0x64)&2)) return 1; return 0;
}
static int ps2_wait_read(void) {
    int i; for (i=0;i<100000;i++) if (inb(0x64)&1) return 1; return 0;
}
static void ps2_command(uint8_t cmd) { if (ps2_wait_write()) { outb(0x64,cmd); io_wait(); } }
static void ps2_data(uint8_t data) { if (ps2_wait_write()) { outb(0x60,data); io_wait(); } }
static int mouse_send(uint8_t value) {
    ps2_command(0xD4); if (!ps2_wait_write()) return 0; outb(0x60,value); io_wait();
    return ps2_wait_read() && inb(0x60) == 0xFA;
}
static int mouse_ready = 0;
static void init_mouse(void) {
    uint8_t cfg;
    ps2_command(0xAE);                 /* enable keyboard port */
    ps2_command(0xA8);                 /* enable auxiliary port */
    ps2_command(0x20);                 /* read controller config */
    if (!ps2_wait_read()) return;
    cfg = inb(0x60);
    cfg &= (uint8_t)~0x33;             /* enable keyboard/aux clocks, disable IRQs */
    cfg |= 0x40;                       /* translate keyboard set 2 to set 1 */
    ps2_command(0x60); ps2_data(cfg);
    ps2_command(0xAE);                 /* enable keyboard interface */
    ps2_command(0xA8);                 /* enable auxiliary interface */
    mouse_send(0xF6);                  /* defaults */
    if (mouse_send(0xF4)) mouse_ready = 1; /* stream data */
}

#define APP_NONE 0
#define APP_EDGRE 1
#define APP_FILES 2
#define APP_RECYCLE 3
#define APP_CALC 4
#define APP_NOTEPAD 5
#define APP_ABOUT 6
#define APP_TASKMGR 7
#define APP_DOWNLOADS 8
#define APP_POWER 9
#define APP_CLEANER 10
#define APP_SETUP 11
#define APP_FORMAT 12
static int active_app = APP_NONE;
static int start_open = 0;
static int dragging = 0;
static int drag_dx = 0, drag_dy = 0;
static int mouse_x = 80, mouse_y = 90;
static int mouse_buttons = 0;
static int address_focus = 0;
static char address[96] = "W12://WELCOME";
static char note_text[256] = "Welcome to Windows12!";
static int note_len = 21;
static int calc_value = 0, calc_accum = 0, calc_pending = 0, calc_op = 0;
static int downloaded_calc = 0, downloaded_note = 0, downloaded_cleaner = 0;
static int calc_installed = 0, note_installed = 0, cleaner_installed = 0;
/* EXR1 is a tiny, whitelisted package bytecode format interpreted by this kernel. */
static uint8_t exr_downloads[3][64];
static uint8_t exr_installed[3][64];
static uint32_t exr_download_sizes[3], exr_installed_sizes[3];
static int setup_confirm = 0;
static char format_status[112] = "Ready to clear Windows12 boot markers.";
static char page_title[80] = "Welcome to Windows12";
static char page_body[512] = "Welcome to the local Windows12 site.";
static char page_link[96] = "HOME.W12";
static char page_link_label[64] = "Home";
static int page_loaded = 0;
static char nav_history[16][96];
static int nav_count = 0, nav_pos = -1;
static int nav_suppress = 0;
static int logged_in = 0, shutdown_screen = 0, restart_screen = 0, boot_splash = 1;
static int restart_ticks = 0, boot_splash_ticks = 0;
static int bounce_active = 0;
static int cleaner_chaos = 0;
static int bounce_x[3] = {160, 390, 610};
static int bounce_y[3] = {150, 280, 190};
static int bounce_vx[3] = {4, -5, 6};
static int bounce_vy[3] = {3, 4, -3};
static uint32_t chaos_seed = 0x12345678U;
static int chaos_counter = 0;
static int cursor_drawn = 0, cursor_old_x = 0, cursor_old_y = 0;
static uint32_t cursor_saved[18][14];
static int win_x = 0, win_y = 0, win_w = 720, win_h = 500;

static uint32_t random32(void) {
    chaos_seed = chaos_seed * 1664525U + 1013904223U;
    return chaos_seed;
}
static int random_range(int limit) {
    if (limit <= 0) return 0;
    return (int)(random32() % (uint32_t)limit);
}
static int equals_ci(const char *a, const char *b) {
    int i=0;
    while (a[i] && b[i]) {
        char ca=a[i], cb=b[i];
        if (ca>='a'&&ca<='z') ca-=32;
        if (cb>='a'&&cb<='z') cb-=32;
        if (ca!=cb) return 0;
        i++;
    }
    return a[i]==0 && b[i]==0;
}
static void open_app(int app) {
    active_app = app; start_open = 0; address_focus = 0; dragging = 0;
    win_w = (int)screen_w - 150; if (win_w > 850) win_w = 850; if (win_w < 520) win_w = (int)screen_w - 24;
    win_h = (int)screen_h - 150; if (win_h > 590) win_h = 590; if (win_h < 330) win_h = (int)screen_h - 90;
    win_x = ((int)screen_w - win_w)/2; win_y = ((int)screen_h - 48 - win_h)/2; if (win_y < 8) win_y = 8;
    ui_dirty = 1;
}
static void set_address(const char *value) {
    int i=0; while (value[i] && i<94) { address[i]=value[i]; i++; } address[i]=0;
}
static int exr_index(int app) {
    if (app == APP_CALC) return 0;
    if (app == APP_NOTEPAD) return 1;
    if (app == APP_CLEANER) return 2;
    return -1;
}
static const char *exr_name(int idx) {
    if(idx==0) return "CALC.EXR";
    if(idx==1) return "NOTEPAD.EXR";
    if(idx==2) return "CLEANER.EXR";
    return "";
}
static const char *exr_download_path(int idx) {
    if(idx==0) return "/WINDOWS12/DOWNLOADS/CALC.EXR";
    if(idx==1) return "/WINDOWS12/DOWNLOADS/NOTEPAD.EXR";
    if(idx==2) return "/WINDOWS12/DOWNLOADS/CLEANER.EXR";
    return "";
}
static const char *exr_installed_path(int idx) {
    if(idx==0) return "/WINDOWS12/APPS/CALC.EXR";
    if(idx==1) return "/WINDOWS12/APPS/NOTEPAD.EXR";
    if(idx==2) return "/WINDOWS12/APPS/CLEANER.EXR";
    return "";
}
static int load_exr(int idx,int installed,uint8_t *out,uint32_t *out_size) {
    uint32_t size=0;
    if(idx<0||idx>2||!out||!out_size) return 0;
    if(installed && exr_installed_sizes[idx]) {
        size=exr_installed_sizes[idx];
        for(uint32_t i=0;i<size;i++) out[i]=exr_installed[idx][i];
        *out_size=size; return 1;
    }
    if(!installed && exr_download_sizes[idx]) {
        size=exr_download_sizes[idx];
        for(uint32_t i=0;i<size;i++) out[i]=exr_downloads[idx][i];
        *out_size=size; return 1;
    }
    if(w12_fat32_is_mounted()) {
        const char *path=installed?exr_installed_path(idx):exr_download_path(idx);
        if(w12_fat32_read_file(path,out,64,&size)) { *out_size=size; return 1; }
    }
    return 0;
}
static void refresh_installed_apps(void) {
    uint8_t data[64],id=0; uint32_t size=0; int i;
    calc_installed=note_installed=cleaner_installed=0;
    downloaded_calc=downloaded_note=downloaded_cleaner=0;
    for(i=0;i<3;i++) { exr_installed_sizes[i]=0; exr_download_sizes[i]=0; }
    if(!w12_fat32_is_mounted()) return;
    if(w12_fat32_read_file(exr_installed_path(0),data,sizeof(data),&size) && w12_exr_validate(data,size,&id) && id==1) { calc_installed=1; exr_installed_sizes[0]=size; for(i=0;i<(int)size;i++)exr_installed[0][i]=data[i]; }
    if(w12_fat32_read_file(exr_installed_path(1),data,sizeof(data),&size) && w12_exr_validate(data,size,&id) && id==2) { note_installed=1; exr_installed_sizes[1]=size; for(i=0;i<(int)size;i++)exr_installed[1][i]=data[i]; }
    if(w12_fat32_read_file(exr_installed_path(2),data,sizeof(data),&size) && w12_exr_validate(data,size,&id) && id==3) { cleaner_installed=1; exr_installed_sizes[2]=size; for(i=0;i<(int)size;i++)exr_installed[2][i]=data[i]; }
    if(w12_fat32_read_file(exr_download_path(0),data,sizeof(data),&size) && w12_exr_validate(data,size,&id) && id==1) { downloaded_calc=1; exr_download_sizes[0]=size; for(i=0;i<(int)size;i++)exr_downloads[0][i]=data[i]; }
    if(w12_fat32_read_file(exr_download_path(1),data,sizeof(data),&size) && w12_exr_validate(data,size,&id) && id==2) { downloaded_note=1; exr_download_sizes[1]=size; for(i=0;i<(int)size;i++)exr_downloads[1][i]=data[i]; }
    if(w12_fat32_read_file(exr_download_path(2),data,sizeof(data),&size) && w12_exr_validate(data,size,&id) && id==3) { downloaded_cleaner=1; exr_download_sizes[2]=size; for(i=0;i<(int)size;i++)exr_downloads[2][i]=data[i]; }
}
static void download_app(int app) {
    int idx=exr_index(app); uint8_t data[64];uint32_t size=0; w12_blob_t blob;
    if(idx<0) return;
    blob=w12_pack_find(exr_name(idx));
    if(blob.data&&blob.size<=sizeof(data)) {
        size=blob.size;
        for(uint32_t i=0;i<size;i++) data[i]=blob.data[i];
    } else if(!w12_exr_make_builtin((uint8_t)(idx+1),data,sizeof(data),&size)) return;
    if(w12_fat32_is_mounted()) {
        if(!w12_fat32_write_file(exr_download_path(idx),data,size)) { set_address("W12://DOWNLOAD-ERROR");ui_dirty=1;return; }
    }
    for(uint32_t i=0;i<size;i++) exr_downloads[idx][i]=data[i];
    exr_download_sizes[idx]=size;
    if(app==APP_CALC) downloaded_calc=1;
    else if(app==APP_NOTEPAD) downloaded_note=1;
    else if(app==APP_CLEANER) downloaded_cleaner=1;
    set_address("W12://DOWNLOADS");active_app=APP_EDGRE;address_focus=0;ui_dirty=1;
}
static void install_app(int app) {
    int idx=exr_index(app);uint8_t data[64],id=0;uint32_t size=0;
    if(idx<0 || !load_exr(idx,0,data,&size) || !w12_exr_validate(data,size,&id) || id!=(uint8_t)(idx+1)) return;
    if(w12_fat32_is_mounted() && !w12_fat32_write_file(exr_installed_path(idx),data,size)) return;
    for(uint32_t i=0;i<size;i++) exr_installed[idx][i]=data[i];
    exr_installed_sizes[idx]=size;
    if(app==APP_CALC) calc_installed=1;
    else if(app==APP_NOTEPAD) note_installed=1;
    else if(app==APP_CLEANER) cleaner_installed=1;
    ui_dirty=1;
}
static void start_bounce(void) {
    int i;
    bounce_active = 1;
    for (i=0;i<3;i++) {
        bounce_x[i] = 80 + i * ((int)screen_w / 4);
        bounce_y[i] = 100 + i * 55;
        bounce_vx[i] = (i==1 ? -5 : 4+i);
        bounce_vy[i] = (i==2 ? -4 : 3+i);
    }
}
static void launch_exr(int app) {
    int idx=exr_index(app);uint8_t data[64],id=0;uint32_t size=0;
    if(idx<0 || !load_exr(idx,1,data,&size) || !w12_exr_validate(data,size,&id)) return;
    if(id==1) open_app(APP_CALC);
    else if(id==2) open_app(APP_NOTEPAD);
    else if(id==3) { cleaner_chaos=1;open_app(APP_CLEANER); }
}
static int format_exr_available(void) {
    uint8_t data[64],id=0;
    uint32_t size=0;
    w12_blob_t blob=w12_pack_find("FORMAT.EXR");
    if(blob.data && blob.size<=sizeof(data)) {
        size=blob.size;
        for(uint32_t i=0;i<size;i++) data[i]=blob.data[i];
    } else if(w12_fat32_is_mounted()) {
        if(!w12_fat32_read_file("/WINDOWS12/APPS/FORMAT.EXR",data,sizeof(data),&size) &&
           !w12_fat32_read_file("/SETUP/FORMAT.EXR",data,sizeof(data),&size)) return 0;
    } else return 0;
    return w12_exr_validate(data,size,&id) && id==5;
}
static void launch_format_exr(void) {
    if(!format_exr_available()) {
        format_status[0]=0;
        {
            const char *msg="FORMAT.EXR package is unavailable or invalid.";
            unsigned i=0; while(msg[i]&&i<sizeof(format_status)-1){format_status[i]=msg[i];i++;}
            format_status[i]=0;
        }
        ui_dirty=1;
        return;
    }
    {
        const char *msg="Ready to clear Windows12 boot markers.";
        unsigned i=0; while(msg[i]&&i<sizeof(format_status)-1){format_status[i]=msg[i];i++;}
        format_status[i]=0;
    }
    open_app(APP_FORMAT);
}
static void history_push(const char *value) {
    int i=0;
    if(nav_suppress) return;
    if(nav_pos>=0 && equals_ci(nav_history[nav_pos],value)) return;
    if(nav_pos<0 || !equals_ci(nav_history[nav_pos],value)) {
        nav_pos++;
        if(nav_pos>=16) { for(i=1;i<16;i++) set_address(nav_history[i]); nav_pos=15; }
        if(nav_pos<16) {
            i=0;while(value[i]&&i<95){nav_history[nav_pos][i]=value[i];i++;}nav_history[nav_pos][i]=0;
            nav_count=nav_pos+1;
        }
    }
}
static int starts_with(const char *s,const char *prefix);
static void navigate_to(const char *value,int push) {
    char target[96]; int i=0;
    while(value[i]&&i<94){target[i]=value[i];i++;}target[i]=0;
    address_focus=0;
    if(push) history_push(target);
    if(equals_ci(target,"BOUNCE.W12") || equals_ci(target,"W12://BOUNCE")) {
        start_bounce();set_address("bounce.w12");page_loaded=0;active_app=APP_EDGRE;
    } else if(equals_ci(target,"STOP.W12") || equals_ci(target,"W12://STOP")) {
        bounce_active=0;set_address("stop.w12");page_loaded=0;active_app=APP_EDGRE;
    } else if(equals_ci(target,"W12://STORE")) {
        set_address("W12://STORE");page_loaded=0;active_app=APP_EDGRE;
    } else if(equals_ci(target,"W12://DOWNLOADS")) {
        set_address("W12://DOWNLOADS");page_loaded=0;active_app=APP_EDGRE;
    } else if(equals_ci(target,"W12://WELCOME")) {
        set_address("W12://WELCOME");page_loaded=0;active_app=APP_EDGRE;
    } else if(equals_ci(target,"W12://ABOUT")) {
        set_address("W12://ABOUT");page_loaded=0;active_app=APP_EDGRE;
    } else if(equals_ci(target,"W12://HELP")) {
        set_address("W12://HELP");page_loaded=0;active_app=APP_EDGRE;
    } else {
        const char *domain=target;
        if(starts_with(target,"W12://")) domain=target+6;
        if(w12_w12_load_page(domain,page_title,sizeof(page_title),page_body,sizeof(page_body),page_link,sizeof(page_link),page_link_label,sizeof(page_link_label))) {
            page_loaded=1;
            set_address(target);
            active_app=APP_EDGRE;
        } else {
            page_loaded=0;
            set_address(target);
            active_app=APP_EDGRE;
        }
    }
    ui_dirty=1;
}
static void browser_go(void) {
    if(equals_ci(address,"LIMPADOR DE VIRUS 100% CONFIAVEL.EXR")) {
        if(cleaner_installed) launch_exr(APP_CLEANER); else navigate_to("W12://STORE",1);
    } else if(equals_ci(address,"CALC.EXR") || equals_ci(address,"CALCULATOR.EXR")) {
        if(calc_installed) launch_exr(APP_CALC); else navigate_to("W12://STORE",1);
    } else if(equals_ci(address,"NOTEPAD.EXR")) {
        if(note_installed) launch_exr(APP_NOTEPAD); else navigate_to("W12://STORE",1);
    } else if(equals_ci(address,"FORMAT.EXR")) {
        launch_format_exr();
    } else navigate_to(address,1);
    ui_dirty=1;
}
static void history_back(void) {
    if(nav_pos<=0) return;
    nav_pos--;nav_suppress=1;navigate_to(nav_history[nav_pos],0);nav_suppress=0;
}
static void history_forward(void) {
    if(nav_pos<0 || nav_pos+1>=nav_count) return;
    nav_pos++;nav_suppress=1;navigate_to(nav_history[nav_pos],0);nav_suppress=0;
}
static void open_file_item(int item) {
    if(item==0) navigate_to("WELCOME.W12",1);
    else if(item==1) navigate_to("STORE.W12",1);
    else if(item==2) navigate_to("BOUNCE.W12",1);
    else if(item==3) navigate_to("STOP.W12",1);
    else if(item==4) { if(calc_installed) launch_exr(APP_CALC); else navigate_to("W12://DOWNLOADS",1); }
    else if(item==5) { if(note_installed) launch_exr(APP_NOTEPAD); else navigate_to("W12://DOWNLOADS",1); }
    else if(item==6) { if(cleaner_installed) launch_exr(APP_CLEANER); else navigate_to("W12://DOWNLOADS",1); }
    else if(item==7) launch_format_exr();
    else open_app(APP_DOWNLOADS);
}

static void draw_icon(int x, int y, const char *label, int type) {
    rect(x+3,y+3,42,36,6,20,43);
    rect(x,y,42,36,230,239,246);
    if (type == 0) {
        rect(x+5,y+5,15,12,0,105,204); rect(x+22,y+5,15,12,0,105,204);
        rect(x+5,y+19,15,12,0,105,204); rect(x+22,y+19,15,12,0,105,204);
    } else if (type == 1) {
        rect(x+6,y+12,30,18,235,174,47); rect(x+6,y+8,14,6,255,212,80);
    } else {
        rect(x+11,y+5,20,25,157,185,208); rect(x+15,y+9,12,2,70,95,120);
    }
    draw_text(x-5,y+43,label,1,255,255,255);
}
static void draw_logo(int x, int y, int s) {
    rect(x,y,s,s,255,255,255);
    rect(x+2,y+2,s/2-3,s/2-3,0,103,205);
    rect(x+s/2+1,y+2,s/2-3,s/2-3,0,103,205);
    rect(x+2,y+s/2+1,s/2-3,s/2-3,0,103,205);
    rect(x+s/2+1,y+s/2+1,s/2-3,s/2-3,0,103,205);
}
static void button(int x,int y,int w,int h,const char *label,int selected) {
    rect(x,y,w,h,selected?210:244,selected?228:247,selected?248:250);
    outline(x,y,w,h,selected?30:145,selected?105:160,selected?180:175);
    draw_text(x+8,y+(h-7)/2,label,1,25,45,70);
}
static void draw_wallpaper(void) {
    int y;
    for (y=0;y<(int)screen_h;y++) {
        uint8_t rr=(uint8_t)(3+y*18/(screen_h?screen_h:1));
        uint8_t gg=(uint8_t)(31+y*65/(screen_h?screen_h:1));
        uint8_t bb=(uint8_t)(91+y*80/(screen_h?screen_h:1));
        rect(0,y,(int)screen_w,1,rr,gg,bb);
    }
    for (y=50;y<(int)screen_h-65;y+=8) {
        int x=(int)(screen_w/4)+(y/3);
        rect(x,y,(int)(screen_w/2),1,8,58,116);
    }
}
static void draw_taskbar(void) {
    int y=(int)screen_h-46;
    rect(0,y,(int)screen_w,46,11,34,76);
    rect(0,y,(int)screen_w,2,78,159,226);
    rect(8,y+7,112,32,45,139,57); outline(8,y+7,112,32,125,190,136);
    draw_logo(17,y+13,19); draw_text(43,y+19,"START",1,255,255,255);
    if (active_app != APP_NONE) {
        rect(132,y+7,190,32,23,85,145); outline(132,y+7,190,32,73,139,196);
        draw_text(144,y+19,"WINDOW ACTIVE",1,255,255,255);
    }
    rect((int)screen_w-120,y+7,112,32,20,58,96);
    draw_text((int)screen_w-107,y+19,mouse_ready?"PS2 MOUSE OK":"MOUSE CHECK",1,225,240,255);
}
static void draw_start_menu(void) {
    int x=8, y=(int)screen_h-46-285;
    rect(x+5,y+5,250,280,5,18,42);
    rect(x,y,250,280,227,235,245); outline(x,y,250,280,245,247,250);
    rect(x,y,250,34,0,75,153); draw_text(x+12,y+13,"WINDOWS12",1,255,255,255);
    button(x+10,y+42,230,27,"EDGRE BROWSER",0);
    button(x+10,y+73,230,27,"FILE EXPLORER",0);
    button(x+10,y+104,230,27,"APP STORE",0);
    button(x+10,y+135,230,27,"TASK MANAGER",0);
    button(x+10,y+166,230,27,"DOWNLOADS",0);
    if (calc_installed) button(x+10,y+197,105,25,"CALCULATOR",0);
    if (note_installed) button(x+130,y+197,105,25,"NOTEPAD",0);
    if (cleaner_installed) button(x+10,y+225,230,24,"LIMPADOR CONFIAVEL",0);
    button(x+10,y+253,105,22,"LOG OFF",0);
    button(x+130,y+253,105,22,"POWER",0);
}
static void draw_window_frame(const char *title) {
    rect(win_x+8,win_y+9,win_w,win_h,4,15,35);
    rect(win_x,win_y,win_w,win_h,231,237,246);
    rect(win_x,win_y,win_w,35,0,75,153);
    draw_logo(win_x+8,win_y+7,21);
    draw_text(win_x+38,win_y+13,title,1,255,255,255);
    rect(win_x+win_w-30,win_y+5,23,24,195,48,55);
    draw_text(win_x+win_w-23,win_y+13,"X",1,255,255,255);
}
static int starts_with(const char *s,const char *prefix) {
    int i=0; while(prefix[i]) { char a=s[i], b=prefix[i]; if(a>='a'&&a<='z')a-=32; if(b>='a'&&b<='z')b-=32; if(a!=b)return 0; i++; } return 1;
}
static void draw_browser(void) {
    int x=win_x+16, y=win_y+50, w=win_w-32;
    int py;
    rect(x,y,w,38,207,219,232);
    button(x+4,y+6,25,25,"<",0);
    button(x+32,y+6,25,25,">",0);
    draw_text(x+62,y+15,"URL",1,40,55,75);
    rect(x+87,y+6,w-165,25,255,255,255); outline(x+87,y+6,w-165,25,145,160,177);
    draw_text(x+94,y+15,address,1,25,45,70);
    button(x+w-68,y+6,58,25,"GO",0);
    py=y+50;
    rect(x,py,w,win_h-115,255,255,255); outline(x,py,w,win_h-115,195,205,218);
    if (starts_with(address,"W12://STORE")) {
        draw_text(x+22,py+18,"EDGRE APP STORE",2,0,69,138);
        draw_text(x+22,py+48,"DOWNLOAD AN EXR PACKAGE, THEN INSTALL IT FROM DOWNLOADS.",1,65,80,100);
        button(x+22,py+76,300,31,downloaded_calc?"CALCULATOR DOWNLOADED":"DOWNLOAD CALCULATOR.EXR",0);
        button(x+22,py+115,300,31,downloaded_note?"NOTEPAD DOWNLOADED":"DOWNLOAD NOTEPAD.EXR",0);
        button(x+22,py+154,360,31,downloaded_cleaner?"LIMPADOR DOWNLOADED":"DOWNLOAD LIMPADOR DE VIRUS 100% CONFIAVEL",0);
        draw_text(x+22,py+203,"DOWNLOADING DOES NOT INSTALL THE APP.",1,110,75,70);
    } else if (starts_with(address,"W12://DOWNLOADS")) {
        draw_text(x+22,py+18,"DOWNLOAD MANAGER",2,0,69,138);
        draw_text(x+22,py+48,"INSTALL DOWNLOADED PACKAGES HERE.",1,65,80,100);
        draw_text(x+22,py+82,"CALCULATOR.EXR",1,45,60,80);
        button(x+w-180,py+70,145,27,calc_installed?"INSTALLED":(downloaded_calc?"INSTALL":"NOT DOWNLOADED"),0);
        draw_text(x+22,py+120,"NOTEPAD.EXR",1,45,60,80);
        button(x+w-180,py+108,145,27,note_installed?"INSTALLED":(downloaded_note?"INSTALL":"NOT DOWNLOADED"),0);
        draw_text(x+22,py+158,"LIMPADOR DE VIRUS 100% CONFIAVEL",1,45,60,80);
        button(x+w-180,py+146,145,27,cleaner_installed?"INSTALLED":(downloaded_cleaner?"INSTALL":"NOT DOWNLOADED"),0);
        draw_text(x+22,py+204,"PACKAGES LIVE IN RAM UNTIL RESTART.",1,110,75,70);
    } else if (starts_with(address,"W12://BOUNCE")) {
        draw_text(x+22,py+22,"BOUNCE.W12",2,0,69,138);
        draw_text(x+22,py+63,bounce_active?"THREE WINDOWS ARE BOUNCING ON THE DESKTOP.":"THE BOUNCE WINDOWS ARE STOPPED.",1,45,60,80);
        draw_text(x+22,py+95,"TYPE STOP.W12 IN THE ADDRESS BAR TO STOP THEM.",1,45,60,80);
        button(x+22,py+130,170,32,"OPEN BOUNCE AGAIN",0);
    } else if (starts_with(address,"W12://STOP")) {
        draw_text(x+22,py+25,"STOP.W12",2,0,69,138);
        draw_text(x+22,py+67,"THE THREE BOUNCING WINDOWS HAVE STOPPED.",1,45,60,80);
    } else if (starts_with(address,"W12://ABOUT")) {
        draw_text(x+22,py+25,"ABOUT WINDOWS12",2,0,69,138);
        draw_text(x+22,py+63,"WINDOWS12 CHATGPT VERSION - BUILD 08",1,45,60,80);
        draw_text(x+22,py+89,"KERNEL: X86-64 / LIMINE 12.11.3",1,45,60,80);
        draw_text(x+22,py+115,"INPUT: POLLED PS/2 MOUSE + KEYBOARD",1,45,60,80);
        draw_text(x+22,py+141,"FILES: RAM VFS + EXR1 PACKAGES",1,45,60,80);
        draw_text(x+22,py+167,"EDGRE: LOCAL W12 SITE ENGINE",1,45,60,80);
    } else if (starts_with(address,"W12://HELP")) {
        draw_text(x+22,py+25,"EDGRE HELP",2,0,69,138);
        draw_text(x+22,py+63,"TYPE WELCOME.W12, STORE.W12 OR DOWNLOADS.W12.",1,45,60,80);
        draw_text(x+22,py+89,"TYPE BOUNCE.W12 TO OPEN THREE WINDOWS.",1,45,60,80);
        draw_text(x+22,py+115,"TYPE STOP.W12 TO STOP THE BOUNCE WINDOWS.",1,45,60,80);
    } else if (starts_with(address,"W12://WELCOME") || address[0] == 0) {
        draw_text(x+22,py+25,"WELCOME TO WINDOWS12",2,0,69,138);
        draw_text(x+22,py+62,"YOUR DESKTOP IS RUNNING.",1,45,60,80);
        draw_text(x+22,py+88,"EDGRE LOCAL WEB ENGINE IS READY.",1,45,60,80);
        button(x+22,py+125,190,34,"OPEN APP STORE",0);
        button(x+225,py+125,170,34,"OPEN DOWNLOADS",0);
        button(x+22,py+170,190,34,"BOUNCE.W12",0);
        draw_text(x+22,py+220,"LOCAL W12 SITES - INTERNET NOT ENABLED YET.",1,115,125,145);
    } else {
        draw_text(x+22,py+25,"PAGE NOT FOUND - 404",2,170,40,45);
        draw_text(x+22,py+65,"THIS W12 ADDRESS DOES NOT EXIST.",1,45,60,80);
        draw_text(x+22,py+95,"TRY W12://WELCOME OR W12://STORE.",1,45,60,80);
    }
    draw_text(x+8,win_y+win_h-23,"EDGRE  |  W12 LOCAL WEB",1,70,85,105);
}

static void draw_files(void) {
    int x=win_x+18,y=win_y+52;
    const char *names[8]={"WELCOME.W12","STORE.W12","BOUNCE.W12","STOP.W12","CALCULATOR.EXR","NOTEPAD.EXR","LIMPADOR DE VIRUS 100% CONFIAVEL.EXR","FORMAT.EXR"};
    const char *types[8]={"W12 SITE","W12 SITE","W12 SITE","W12 SITE","EXR PACKAGE","EXR PACKAGE","EXR PACKAGE","SYSTEM UTILITY"};
    int i;
    draw_text(x,y,"THIS PC  >  WINDOWS12",1,36,55,76);
    rect(x,y+23,win_w-36,1,180,192,207);
    draw_text(x+10,y+42,"NAME",1,90,105,120);
    draw_text(x+350,y+42,"TYPE / STATUS",1,90,105,120);
    for(i=0;i<8;i++) {
        int yy=y+65+i*36;
        int ready=(i==4?downloaded_calc:(i==5?downloaded_note:(i==6?downloaded_cleaner:1)));
        if(mouse_x>win_x+25 && mouse_x<win_x+win_w-25 && mouse_y>yy-5 && mouse_y<yy+28) rect(x+3,yy-7,win_w-48,31,210,228,244);
        rect(x+9,yy,25,22,i<4?0:(i==7?180:225),i<4?112:(i==7?45:178),i<4?190:(i==7?35:45));
        draw_text(x+45,yy+7,names[i],1,40,55,75);
        if(i==4 && calc_installed) draw_text(x+350,yy+7,"INSTALLED",1,30,130,65);
        else if(i==5 && note_installed) draw_text(x+350,yy+7,"INSTALLED",1,30,130,65);
        else if(i==6 && cleaner_installed) draw_text(x+350,yy+7,"INSTALLED",1,30,130,65);
        else if(i==7) draw_text(x+350,yy+7,format_exr_available()?"AVAILABLE":"MISSING",1,format_exr_available()?30:180,format_exr_available()?130:35,65);
        else if(i>=4 && ready) draw_text(x+350,yy+7,"DOWNLOADED",1,150,95,20);
        else draw_text(x+350,yy+7,types[i],1,100,115,130);
    }
    draw_text(x+8,win_y+win_h-24,"W12 SITES AND SYSTEM EXR UTILITIES",1,95,105,120);
}

static void draw_task_manager(void) {
    int x=win_x+22, y=win_y+58;
    draw_text(x,y,"TASK MANAGER",2,0,69,138);
    draw_text(x,y+37,"PROCESS",1,90,105,120);
    draw_text(x+280,y+37,"STATUS",1,90,105,120);
    draw_text(x,y+65,"EDGRE",1,35,55,75);
    draw_text(x+280,y+65,"READY",1,30,130,65);
    draw_text(x,y+91,"FILE EXPLORER",1,35,55,75);
    draw_text(x+280,y+91,"READY",1,30,130,65);
    draw_text(x,y+117,"CALCULATOR.EXR",1,35,55,75);
    draw_text(x+280,y+117,calc_installed?"INSTALLED":"NOT INSTALLED",1,100,105,115);
    draw_text(x,y+143,"NOTEPAD.EXR",1,35,55,75);
    draw_text(x+280,y+143,note_installed?"INSTALLED":"NOT INSTALLED",1,100,105,115);
    draw_text(x,y+169,"BOUNCE.W12 - 3 WINDOWS",1,35,55,75);
    draw_text(x+280,y+169,bounce_active?"RUNNING":"STOPPED",1,bounce_active?190:30,bounce_active?110:130,65);
    draw_text(x,y+195,"CLEANER VISUAL EFFECT",1,35,55,75);
    draw_text(x+280,y+195,cleaner_chaos?"RUNNING UNTIL RESTART":"NOT RUNNING",1,cleaner_chaos?200:30,cleaner_chaos?90:130,65);
    button(x,y+235,190,32,"END BOUNCE WINDOWS",0);
    draw_text(x+210,y+247,"RAM ONLY - NO HOST PROCESSES",1,90,105,120);
}
static void draw_power(void) {
    int x=win_x+25,y=win_y+65;
    draw_text(x,y,"POWER",2,0,69,138);
    draw_text(x,y+45,"WHAT DO YOU WANT WINDOWS12 TO DO?",1,45,60,80);
    button(x,y+85,220,42,"RESTART WINDOWS12",0);
    button(x,y+140,220,42,"SHUT DOWN WINDOWS12",0);
    draw_text(x,y+205,"RESTART CLEARS SESSION RAM AND THE PRANK EFFECT.",1,100,110,125);
}
static void draw_cleaner(void) {
    int x=win_x+24,y=win_y+65;
    draw_text(x,y,"LIMPADOR DE VIRUS 100% CONFIAVEL",2,190,35,35);
    draw_text(x,y+48,"CLEANING SYSTEM...",1,35,55,75);
    draw_text(x,y+78,"VISUAL CHAOS MODE ACTIVE.",1,190,35,35);
    draw_text(x,y+108,"THIS EFFECT STAYS UNTIL WINDOWS12 RESTARTS.",1,45,60,80);
    draw_text(x,y+138,"NO HOST FILES OR SHARED FOLDERS ARE ACCESSED.",1,45,60,80);
}
static void draw_boot_splash(void) {
    int cx=(int)screen_w/2, cy=(int)screen_h/2;
    rect(0,0,(int)screen_w,(int)screen_h,5,35,100);
    draw_logo(cx-34,cy-100,68);
    draw_text(cx-150,cy-10,"WINDOWS12 CHATGPT VERSION",2,255,255,255);
    draw_text(cx-74,cy+34,"STARTING SYSTEM",1,210,230,255);
    rect(cx-120,cy+64,240,8,15,60,120);
    rect(cx-120,cy+64,(boot_splash_ticks*240)/12,8,80,185,255);
}
static void draw_restart(void) {
    int cx=(int)screen_w/2, cy=(int)screen_h/2;
    rect(0,0,(int)screen_w,(int)screen_h,4,31,87);
    draw_logo(cx-32,cy-90,64);
    draw_text(cx-120,cy,"WINDOWS12 IS RESTARTING",2,255,255,255);
    rect(cx-110,cy+42,220,8,20,65,125);
    rect(cx-110,cy+42,(restart_ticks*220)/5,8,85,190,255);
}
static void draw_login(void) {
    int cx=(int)screen_w/2, cy=(int)screen_h/2;
    draw_wallpaper();
    draw_logo(cx-38,cy-132,76);
    draw_text(cx-150,cy-35,"WINDOWS12 CHATGPT VERSION",2,255,255,255);
    rect(cx-180,cy+8,360,125,232,238,246); outline(cx-180,cy+8,360,125,255,255,255);
    draw_text(cx-150,cy+32,"WELCOME BACK",2,0,67,130);
    draw_text(cx-150,cy+66,session_username,1,55,70,85);
    button(cx-65,cy+88,130,32,"SIGN IN",0);
}
static void draw_shutdown(void) {
    rect(0,0,(int)screen_w,(int)screen_h,0,30,90);
    draw_logo((int)screen_w/2-30,(int)screen_h/2-90,60);
    draw_text((int)screen_w/2-160,(int)screen_h/2,"WINDOWS12 IS SHUTTING DOWN",2,255,255,255);
    draw_text((int)screen_w/2-125,(int)screen_h/2+35,"IT IS NOW SAFE TO CLOSE THIS VM.",1,220,235,255);
}
static void draw_bounce_windows(void) {
    int i;
    if(!bounce_active) return;
    for(i=0;i<3;i++) {
        rect(bounce_x[i]+5,bounce_y[i]+6,190,112,3,12,35);
        rect(bounce_x[i],bounce_y[i],190,112,225,233,244);
        rect(bounce_x[i],bounce_y[i],190,25,0,75,153);
        draw_text(bounce_x[i]+8,bounce_y[i]+9,"BOUNCE.W12",1,255,255,255);
        draw_text(bounce_x[i]+12,bounce_y[i]+48,"BOUNCING WINDOW",1,25,50,75);
        draw_text(bounce_x[i]+12,bounce_y[i]+70,"WINDOWS12 DEMO",1,65,85,105);
    }
}
static void draw_cleaner_chaos(void) {
    int i;
    if(!cleaner_chaos) return;
    for(i=0;i<22;i++) {
        int x=random_range((int)screen_w);
        int y=random_range((int)screen_h-46);
        int w=18+random_range(130);
        int h=3+random_range(26);
        uint32_t c=random32();
        rect(x,y,w,h,(uint8_t)c,(uint8_t)(c>>8),(uint8_t)(c>>16));
    }
    if((chaos_counter&1)==0) {
        int y=random_range((int)screen_h-46);
        rect(0,y,(int)screen_w,2,255,255,255);
    }
}
static void draw_calculator(void) {
    int x=win_x+24,y=win_y+65;
    rect(x,y,win_w-48,55,255,255,255); outline(x,y,win_w-48,55,145,160,177);
    {
        char buf[32]; int n=0, v=calc_value, neg=0;
        if(v<0) { neg=1; v=-v; }
        if(v==0) buf[n++]='0';
        else { char tmp[24]; int t=0; while(v>0&&t<20){tmp[t++]=(char)('0'+v%10);v/=10;} while(t>0)buf[n++]=tmp[--t]; }
        if(neg) { int i; for(i=n;i>0;i--)buf[i]=buf[i-1];buf[0]='-';n++; }
        buf[n]=0; draw_text(x+15,y+20,buf,2,20,40,65);
    }
    draw_text(x,y+75,"BASIC DEMO CALCULATOR",1,40,55,75);
    button(x,y+105,75,38,"7",0); button(x+85,y+105,75,38,"8",0); button(x+170,y+105,75,38,"9",0); button(x+255,y+105,75,38,"+",0);
    button(x,y+150,75,38,"4",0); button(x+85,y+150,75,38,"5",0); button(x+170,y+150,75,38,"6",0); button(x+255,y+150,75,38,"-",0);
    button(x,y+195,75,38,"1",0); button(x+85,y+195,75,38,"2",0); button(x+170,y+195,75,38,"3",0); button(x+255,y+195,75,38,"=",0);
    button(x,y+240,75,38,"0",0); button(x+85,y+240,75,38,"C",0);
}
static void draw_notepad(void) {
    int x=win_x+20,y=win_y+55;
    rect(x,y,win_w-40,win_h-90,255,255,255); outline(x,y,win_w-40,win_h-90,155,165,180);
    draw_text(x+10,y+10,note_text,1,25,35,45);
    draw_text(x+10,win_y+win_h-24,"TYPE WITH THE KEYBOARD. TEXT IS TEMPORARY.",1,100,110,125);
}
static void draw_setup(void) {
    int x=win_x+24, y=win_y+58;
    char size_text[48];
    uint64_t mib=w12_setup_disk_mib();
    uint64_t value=mib;
    int n=0;
    char rev[24];
    do { rev[n++]=(char)('0'+(value%10)); value/=10; } while(value && n<(int)sizeof(rev)-1);
    { int i; for(i=0;i<n;i++) size_text[i]=rev[n-i-1]; size_text[n]=0; }
    draw_text(x,y,"INSTALL WINDOWS12 TO DISK",2,0,69,138);
    draw_text(x,y+34,"DETECTED IDE / ATA DEVICE:",1,55,70,90);
    draw_text(x,y+55,w12_setup_disk_model(),1,25,45,70);
    draw_text(x,y+78,"CAPACITY:",1,55,70,90);
    if(w12_setup_has_disk()) {
        char cap[64]; int i=0,j=0;
        while(size_text[i] && i<40) cap[j++]=size_text[i++];
        cap[j++]=' ';cap[j++]='M';cap[j++]='i';cap[j++]='B';cap[j]=0;
        draw_text(x+85,y+78,cap,1,25,45,70);
    } else {
        draw_text(x+85,y+78,"NOT DETECTED",1,180,35,35);
    }
    rect(x,y+104,win_w-52,1,180,192,207);
    draw_text(x,y+116,w12_setup_status(),1,55,70,90);
    if(w12_setup_installed()) {
        draw_text(x,y+153,"WINDOWS12 IS ALREADY INSTALLED ON THIS DISK.",1,20,125,65);
    } else if(!w12_setup_has_disk()) {
        draw_text(x,y+153,"ATTACH AN IDE DISK TO THIS VM TO INSTALL.",1,180,35,35);
    } else if(!setup_confirm) {
        draw_text(x,y+151,"FORMATS THE FIRST 1 GiB PARTITION AND REWRITES MBR.",1,180,70,25);
        button(x,y+184,270,34,"CONTINUE TO CONFIRM",0);
    } else {
        draw_text(x,y+151,"FINAL WARNING: PARTITION TABLE AND SYSTEM AREA WILL BE REPLACED.",1,190,25,25);
        button(x,y+184,310,34,"ERASE DISK AND INSTALL WINDOWS12",1);
    }
    draw_text(x,y+229,"BIOS BOOT: LIMINE 12.11.3 / FAT32",1,100,110,125);
}

static void draw_format_utility(void) {
    int x=win_x+24, y=win_y+58;
    draw_text(x,y,"WINDOWS12 FORMAT UTILITY",2,0,69,138);
    draw_text(x,y+38,"FORMAT.EXR - SYSTEM RECOVERY TOOL",1,55,70,90);
    draw_text(x,y+74,"DETECTED IDE / ATA DISK:",1,55,70,90);
    draw_text(x+185,y+74,w12_setup_has_disk()?w12_setup_disk_model():"NO IDE DISK DETECTED",1,25,45,70);
    draw_text(x,y+108,"CLEAR THE IDE DISK MBR AND WINDOWS12 BOOT MARKERS.",1,175,45,35);
    draw_text(x,y+132,"WINDOWS12 SETUP WILL OPEN ON THIS SAME DISK.",1,110,75,60);
    draw_text(x,y+166,format_status,1,format_status[0]?30:180,format_status[0]?105:35,70);
    draw_text(x,y+200,"ONE CONFIRMATION STARTS THE RESET.",1,55,70,90);
    button(x,y+238,118,38,"CANCEL",0);
    button(x+135,y+238,330,38,"CONFIRM ERASE AND OPEN SETUP",1);
}

static void draw_app_window(void) {
    if(active_app==APP_NONE) return;
    if(active_app==APP_EDGRE) draw_window_frame("EDGRE - W12 BROWSER");
    else if(active_app==APP_FILES) draw_window_frame("FILES - FILE EXPLORER");
    else if(active_app==APP_RECYCLE) draw_window_frame("RECYCLE BIN");
    else if(active_app==APP_CALC) draw_window_frame("CALCULATOR.EXR");
    else if(active_app==APP_NOTEPAD) draw_window_frame("NOTEPAD.EXR");
    else if(active_app==APP_TASKMGR) draw_window_frame("TASK MANAGER");
    else if(active_app==APP_DOWNLOADS) draw_window_frame("DOWNLOAD MANAGER");
    else if(active_app==APP_POWER) draw_window_frame("POWER OPTIONS");
    else if(active_app==APP_CLEANER) draw_window_frame("LIMPADOR DE VIRUS 100% CONFIAVEL");
    else if(active_app==APP_SETUP) draw_window_frame("WINDOWS12 SETUP");
    else if(active_app==APP_FORMAT) draw_window_frame("FORMAT.EXR - SYSTEM UTILITY");
    else draw_window_frame("ABOUT WINDOWS12");
    if(active_app==APP_EDGRE) draw_browser();
    else if(active_app==APP_FILES) draw_files();
    else if(active_app==APP_RECYCLE) draw_text(win_x+25,win_y+75,"RECYCLE BIN IS EMPTY.",2,35,55,75);
    else if(active_app==APP_CALC) draw_calculator();
    else if(active_app==APP_NOTEPAD) draw_notepad();
    else if(active_app==APP_TASKMGR) draw_task_manager();
    else if(active_app==APP_DOWNLOADS) { set_address("W12://DOWNLOADS"); draw_browser(); }
    else if(active_app==APP_POWER) draw_power();
    else if(active_app==APP_CLEANER) draw_cleaner();
    else if(active_app==APP_SETUP) draw_setup();
    else if(active_app==APP_FORMAT) draw_format_utility();
    else draw_text(win_x+25,win_y+75,"WINDOWS12 BUILD 08 - X86-64",1,35,55,75);
}
static void draw_setup_wizard(void) {
    int px=36, py=62, pw=(int)screen_w-72, ph=(int)screen_h-124;
    int action_y=py+ph-58;
    int half=(pw-80)/2;
    uint64_t mib=w12_setup_disk_mib();
    char size_text[48];
    int n=0;
    uint64_t value=mib;
    char reverse[24];
    int i;

    do { reverse[n++]=(char)('0'+(value%10)); value/=10; }
    while(value && n<(int)sizeof(reverse)-1);
    for(i=0;i<n;i++) size_text[i]=reverse[n-i-1];
    size_text[n]=0;

    rect(0,0,(int)screen_w,(int)screen_h,14,53,101);
    rect(0,0,(int)screen_w,48,7,34,76);
    draw_logo(22,13,23);
    draw_text(56,20,"WINDOWS12 SETUP",1,255,255,255);
    draw_text(22,(int)screen_h-23,"WINDOWS12_CHATGPT_VERSION  BUILD 08",1,210,225,240);

    rect(px+6,py+7,pw,ph,5,20,42);
    rect(px,py,pw,ph,245,247,250);
    outline(px,py,pw,ph,255,255,255);
    rect(px,py,pw,54,0,79,145);
    draw_text(px+24,py+16,"WINDOWS12 INSTALLATION",2,255,255,255);

    if(installer_stage==0) {
        draw_text(px+34,py+82,"LANGUAGE AND REGION",2,24,56,91);
        draw_text(px+34,py+120,"SELECT YOUR LANGUAGE, REGION AND KEYBOARD.",1,55,75,98);
        button(px+34,py+150,half,42,"ENGLISH - UNITED STATES",installer_language==0);
        button(px+46+half,py+150,half,42,"PORTUGUESE - BRAZIL",installer_language==1);
        button(px+34,py+205,360,34,installer_region?"REGION: BRAZIL":"REGION: UNITED STATES",1);
        button(px+34,py+248,360,34,installer_keyboard?"KEYBOARD: PORTUGUESE - ABNT2":"KEYBOARD: US",1);
        button(px+pw/2-112,action_y,224,42,"INSTALL NOW",1);
        button((int)screen_w-175,(int)screen_h-42,145,25,"TRY LIVE MODE",0);
    } else if(installer_stage==1) {
        draw_text(px+34,py+82,"CHOOSE WHAT TO INSTALL",2,24,56,91);
        rect(px+34,py+128,pw-68,84,230,238,246);
        outline(px+34,py+128,pw-68,84,25,105,170);
        draw_text(px+55,py+148,"INSTALL WINDOWS12 ONLY (CLEAN INSTALL)",1,25,55,85);
        draw_text(px+55,py+174,"This installs a fresh Windows12 system on the selected IDE disk.",1,55,75,98);
        button(px+34,py+ph/2+8,22,22,"X",installer_data_acknowledged);
        draw_text(px+66,py+ph/2+14,"I UNDERSTAND THAT ALL DATA ON THE SELECTED DISK WILL BE ERASED.",1,100,45,40);
        button(px+20,action_y,120,40,"BACK",0);
        button(px+pw-190,action_y,170,40,"CONTINUE",installer_data_acknowledged);
    } else if(installer_stage==2) {
        draw_text(px+34,py+88,"LICENSE TERMS",2,24,56,91);
        draw_text(px+34,py+132,"WINDOWS12 IS AN INDEPENDENT HOBBY OPERATING SYSTEM.",1,55,75,98);
        draw_text(px+34,py+158,"THIS BUILD DOES NOT INCLUDE A MICROSOFT LICENSE OR PRODUCT KEY.",1,55,75,98);
        draw_text(px+34,py+184,"THE SOURCE AND THIRD-PARTY NOTICES ARE INCLUDED WITH THIS BUILD.",1,55,75,98);
        button(px+34,py+ph/2+12,22,22,"X",installer_terms_accepted);
        draw_text(px+66,py+ph/2+18,"I ACCEPT THE WINDOWS12 TERMS",1,35,60,85);
        button(px+20,action_y,120,40,"BACK",0);
        button(px+pw-190,action_y,170,40,"CONTINUE",installer_terms_accepted);
    } else if(installer_stage==3) {
        draw_text(px+34,py+84,"SELECT A DRIVE OR PARTITION",1,24,56,91);
        rect(px+30,py+120,pw-60,86,226,235,244);
        outline(px+30,py+120,pw-60,86,w12_setup_has_disk()?35:170,w12_setup_has_disk()?125:45,w12_setup_has_disk()?185:45);
        if(w12_setup_has_disk()) {
            draw_text(px+46,py+136,"DRIVE 0: VMWARE VIRTUAL IDE HARD DRIVE",1,25,55,85);
            draw_text(px+46,py+160,w12_setup_disk_model(),1,65,80,100);
            draw_text(px+pw-190,py+160,size_text,1,25,55,85);
            draw_text(px+pw-155,py+160,"MIB",1,25,55,85);
            draw_text(px+46,py+184,"FAT32 SYSTEM PARTITION - FIRST 1 GIB",1,65,80,100);
        } else {
            draw_text(px+46,py+143,"NO IDE / ATA DISK DETECTED",1,185,35,35);
            draw_text(px+46,py+164,"ATTACH A VIRTUAL IDE DISK AND RESTART SETUP.",1,85,65,65);
        }
        button(px+34,py+ph/2+15,22,22,"X",installer_format_confirmed);
        draw_text(px+66,py+ph/2+21,"FORMAT SELECTED DRIVE (ALL DATA WILL BE ERASED)",1,100,45,40);
        draw_text(px+34,py+ph/2+58,"THE INSTALLER CREATES A FAT32 SYSTEM PARTITION.",1,75,90,110);
        button(px+20,action_y,120,40,"BACK",0);
        button(px+pw-150,action_y,130,40,"NEXT",w12_setup_has_disk()&&installer_format_confirmed);
    } else if(installer_stage==4) {
        draw_text(px+34,py+88,"READY TO INSTALL",2,24,56,91);
        draw_text(px+34,py+130,"INSTALLATION SUMMARY",1,55,75,98);
        draw_text(px+34,py+154,installer_language?"LANGUAGE: PORTUGUESE (BRAZIL)":"LANGUAGE: ENGLISH (UNITED STATES)",1,55,75,98);
        draw_text(px+34,py+180,installer_region?"REGION: BRAZIL":"REGION: UNITED STATES",1,55,75,98);
        draw_text(px+34,py+206,installer_keyboard?"KEYBOARD: PORTUGUESE - ABNT2":"KEYBOARD: US",1,55,75,98);
        draw_text(px+34,py+232,"INSTALL TARGET:",1,55,75,98);
        draw_text(px+200,py+232,w12_setup_has_disk()?w12_setup_disk_model():"NO IDE DISK",1,25,55,85);
        draw_text(px+34,py+258,"FILESYSTEM: FAT32",1,55,75,98);
        draw_text(px+34,py+284,"THE SELECTED DISK WILL BE REPARTITIONED.",1,170,45,40);
        if(installer_progress_text[0]) draw_text(px+34,py+314,installer_progress_text,1,170,45,40);
        button(px+20,action_y,120,40,"BACK",0);
        button(px+pw-190,action_y,170,40,"INSTALL",1);
    } else if(installer_stage==5) {
        int bar_x=px+34, bar_y=py+ph/2, bar_w=pw-68;
        draw_text(px+34,py+90,"INSTALLING WINDOWS12",2,24,56,91);
        draw_text(px+34,py+130,installer_progress_text,1,55,75,98);
        rect(bar_x,bar_y,bar_w,22,218,225,233);
        outline(bar_x,bar_y,bar_w,22,100,125,150);
        if(installer_progress) rect(bar_x+2,bar_y+2,(bar_w-4)*installer_progress/100,18,0,120,205);
        {
            char pct[8]; int v=installer_progress; int q=0; char tmp[4];
            do { tmp[q++]=(char)('0'+v%10); v/=10; } while(v&&q<3);
            pct[0]=0; for(i=0;i<q;i++) pct[i]=tmp[q-i-1]; pct[q]='%'; pct[q+1]=0;
            draw_text(px+34,bar_y+34,pct,1,30,65,100);
        }
        draw_text(px+34,bar_y+70,"DO NOT POWER OFF THE VIRTUAL MACHINE.",1,170,55,40);
    } else if(installer_stage==6) {
        draw_text(px+34,py+112,"WINDOWS12 INSTALLATION COMPLETE!",2,25,125,65);
        draw_text(px+34,py+166,"REMOVE THE INSTALLATION ISO FROM THE VM.",1,45,70,90);
        draw_text(px+34,py+194,"THEN RESTART AND BOOT FROM THE VIRTUAL HARD DISK.",1,45,70,90);
        draw_text(px+34,py+242,"THE NEXT BOOT WILL OPEN WINDOWS12 FIRST START.",1,45,70,90);
    }
}

static void draw_oobe_wizard(void) {
    int px=36, py=62, pw=(int)screen_w-72, ph=(int)screen_h-124;
    int action_y=py+ph-58;
    rect(0,0,(int)screen_w,(int)screen_h,14,53,101);
    rect(0,0,(int)screen_w,48,7,34,76);
    draw_logo(22,13,23);
    draw_text(56,20,"WINDOWS12 FIRST START",1,255,255,255);
    rect(px+6,py+7,pw,ph,5,20,42);
    rect(px,py,pw,ph,245,247,250);
    outline(px,py,pw,ph,255,255,255);
    rect(px,py,pw,54,0,79,145);
    draw_text(px+24,py+16,"WELCOME TO WINDOWS12",2,255,255,255);
    if(oobe_stage==0) {
        draw_text(px+34,py+100,"CONFIRM YOUR LANGUAGE AND KEYBOARD.",1,55,75,98);
        button(px+34,py+140,360,30,installer_language?"LANGUAGE: PORTUGUESE (BRAZIL)":"LANGUAGE: ENGLISH (UNITED STATES)",1);
        button(px+34,py+178,360,30,installer_region?"REGION: BRAZIL":"REGION: UNITED STATES",1);
        button(px+34,py+216,360,30,installer_keyboard?"KEYBOARD: PORTUGUESE - ABNT2":"KEYBOARD: US",1);
        button(px+pw-190,action_y,170,40,"CONTINUE",1);
    } else if(oobe_stage==1) {
        draw_text(px+34,py+95,"CREATE YOUR LOCAL USER",2,24,56,91);
        draw_text(px+34,py+142,"USER NAME:",1,55,75,98);
        rect(px+34,py+168,430,42,255,255,255);
        outline(px+34,py+168,430,42,35,105,170);
        draw_text(px+48,py+184,oobe_username,1,25,45,70);
        draw_text(px+34,py+228,"TYPE A NAME USING THE KEYBOARD.",1,85,95,110);
        button(px+20,action_y,120,40,"BACK",0);
        button(px+pw-190,action_y,170,40,"CONTINUE",1);
    } else if(oobe_stage==2) {
        draw_text(px+34,py+100,"PRIVACY AND SYSTEM OPTIONS",2,24,56,91);
        button(px+34,py+160,22,22,"X",oobe_privacy_local);
        draw_text(px+66,py+166,"KEEP THIS SYSTEM LOCAL AND OFFLINE.",1,35,60,85);
        draw_text(px+34,py+218,"YOUR USER PROFILE WILL BE STORED ON THIS VIRTUAL DISK.",1,75,90,110);
        button(px+20,action_y,120,40,"BACK",0);
        button(px+pw-190,action_y,170,40,"CONTINUE",1);
    } else {
        draw_text(px+34,py+125,"YOUR WINDOWS12 IS READY.",2,25,125,65);
        draw_text(px+34,py+184,"THE DESKTOP AND APPS ARE READY TO USE.",1,45,70,90);
        draw_text(px+34,py+218,"USER:",1,45,70,90);
        draw_text(px+110,py+218,oobe_username,1,25,55,85);
        button(px+pw/2-110,action_y,220,42,"START USING WINDOWS12",1);
    }
}

static void draw_screen(void) {
    if(installer_mode) { draw_setup_wizard(); ui_dirty=0; return; }
    if(oobe_mode) { draw_oobe_wizard(); ui_dirty=0; return; }
    if(boot_splash) { draw_boot_splash(); ui_dirty=0; return; }
    if(restart_screen) { draw_restart(); ui_dirty=0; return; }
    if(shutdown_screen) { draw_shutdown(); ui_dirty=0; return; }
    if(!logged_in) { draw_login(); ui_dirty=0; return; }
    draw_wallpaper();
    draw_cleaner_chaos();
    draw_icon(28,25,"EDGRE",0); draw_icon(28,103,"FILES",1); draw_icon(28,181,"RECYCLE",2);
    draw_icon(28,259,"TASKMGR",2); draw_icon(28,337,"SETUP",1);
    draw_bounce_windows();
    draw_taskbar();
    if(start_open) draw_start_menu();
    draw_app_window();
    ui_dirty=0;
}

/* Mouse cursor save-under so it moves without repainting the whole desktop. */
static const uint8_t cursor_shape[18][14] = {
    {1,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {1,1,0,0,0,0,0,0,0,0,0,0,0,0},
    {1,2,1,0,0,0,0,0,0,0,0,0,0,0},
    {1,2,2,1,0,0,0,0,0,0,0,0,0,0},
    {1,2,2,2,1,0,0,0,0,0,0,0,0,0},
    {1,2,2,2,2,1,0,0,0,0,0,0,0,0},
    {1,2,2,2,2,2,1,0,0,0,0,0,0,0},
    {1,2,2,2,2,2,2,1,0,0,0,0,0,0},
    {1,2,2,2,2,2,2,2,1,0,0,0,0,0},
    {1,2,2,2,2,2,2,2,2,1,0,0,0,0},
    {1,2,2,2,2,2,2,2,2,2,1,0,0,0},
    {1,2,2,2,2,2,2,2,2,2,2,1,0,0},
    {1,2,2,2,2,2,2,2,2,1,1,1,0,0},
    {1,2,2,2,1,2,2,1,0,0,0,0,0,0},
    {1,2,2,1,0,1,2,2,1,0,0,0,0,0},
    {1,2,1,0,0,0,1,2,2,1,0,0,0,0},
    {1,1,0,0,0,0,0,1,2,2,1,0,0,0},
    {0,0,0,0,0,0,0,0,1,1,1,0,0,0}
};
static void cursor_restore(void) {
    int x,y;
    if(!cursor_drawn) return;
    for(y=0;y<18;y++) for(x=0;x<14;x++) {
        int px=cursor_old_x+x, py=cursor_old_y+y;
        if(px>=0&&py>=0&&px<(int)screen_w&&py<(int)screen_h) *pixel_ptr(px,py)=cursor_saved[y][x];
    }
    cursor_drawn=0;
}
static void cursor_draw(void) {
    int x,y;
    cursor_old_x=mouse_x; cursor_old_y=mouse_y;
    for(y=0;y<18;y++) for(x=0;x<14;x++) {
        int px=mouse_x+x, py=mouse_y+y;
        if(px>=0&&py>=0&&px<(int)screen_w&&py<(int)screen_h) {
            cursor_saved[y][x]=*pixel_ptr(px,py);
            if(cursor_shape[y][x]==1) *pixel_ptr(px,py)=pack_rgb(5,15,25);
            else if(cursor_shape[y][x]==2) *pixel_ptr(px,py)=pack_rgb(255,255,255);
        } else cursor_saved[y][x]=0;
    }
    cursor_drawn=1;
}

static void setup_ui_progress(uint8_t percent,const char *status) {
    unsigned i=0;
    installer_stage=5;
    installer_progress=percent;
    while(status && status[i] && i<sizeof(installer_progress_text)-1) {
        installer_progress_text[i]=status[i];
        i++;
    }
    installer_progress_text[i]=0;
    ui_dirty=1;
    cursor_drawn=0;
    draw_screen();
    cursor_draw();
    present_screen();
}

static void load_page(const char *url) { set_address(url); active_app=APP_EDGRE; address_focus=0; ui_dirty=1; }
static void reset_session(void) {
    logged_in=0; shutdown_screen=0; restart_screen=0; active_app=APP_NONE;
    start_open=0; address_focus=0; dragging=0; bounce_active=0; cleaner_chaos=0;
    downloaded_calc=downloaded_note=downloaded_cleaner=0;
    calc_installed=note_installed=cleaner_installed=0;
    { int i,j; for(i=0;i<3;i++) for(j=0;j<64;j++) { exr_downloads[i][j]=0; exr_installed[i][j]=0; } }
    refresh_installed_apps();
    set_address("W12://WELCOME");
    note_len=0; note_text[0]=0;
    calc_value=calc_accum=calc_pending=calc_op=0;
    ui_dirty=1;
}
static void handle_click(int x,int y) {
    int bar_y=(int)screen_h-46;
    if(installer_mode) {
        int px=36, py=62, pw=(int)screen_w-72, ph=(int)screen_h-124;
        int action_y=py+ph-58;
        int half=(pw-80)/2;
        if(installer_stage==0) {
            if(y>=py+150 && y<=py+192) {
                if(x>=px+34 && x<=px+34+half) {
                    installer_language=0; installer_region=0; installer_keyboard=0; ui_dirty=1; return;
                }
                if(x>=px+46+half && x<=px+46+half*2) {
                    installer_language=1; installer_region=1; installer_keyboard=1; ui_dirty=1; return;
                }
            }
            if(y>=py+205 && y<=py+239 && x>=px+34 && x<=px+394) {
                installer_region=!installer_region; ui_dirty=1; return;
            }
            if(y>=py+248 && y<=py+282 && x>=px+34 && x<=px+394) {
                installer_keyboard=!installer_keyboard; ui_dirty=1; return;
            }
            if(y>=action_y && y<=action_y+42 && x>=px+pw/2-112 && x<=px+pw/2+112) {
                installer_stage=1; installer_data_acknowledged=0; ui_dirty=1; return;
            }
            if(y>=((int)screen_h-42) && x>=((int)screen_w-175) && x<((int)screen_w-30)) {
                installer_mode=0; oobe_mode=0; boot_splash=0; logged_in=0; active_app=APP_NONE;
                ui_dirty=1; return;
            }
            return;
        }
        if(installer_stage==1) {
            if(y>=py+ph/2+8 && y<=py+ph/2+34 && x>=px+34 && x<=px+56) {
                installer_data_acknowledged=!installer_data_acknowledged; ui_dirty=1; return;
            }
            if(y>=action_y && y<=action_y+40) {
                if(x<px+150) { installer_stage=0; ui_dirty=1; return; }
                if(x>=px+pw-190 && installer_data_acknowledged) { installer_stage=2; installer_terms_accepted=0; ui_dirty=1; return; }
            }
            return;
        }
        if(installer_stage==2) {
            if(y>=py+ph/2+12 && y<=py+ph/2+34 && x>=px+34 && x<=px+56) {
                installer_terms_accepted=!installer_terms_accepted; ui_dirty=1; return;
            }
            if(y>=action_y && y<=action_y+40) {
                if(x<px+150) { installer_stage=1; ui_dirty=1; return; }
                if(x>=px+pw-190 && installer_terms_accepted) { installer_stage=3; installer_format_confirmed=0; w12_setup_probe(); ui_dirty=1; return; }
            }
            return;
        }
        if(installer_stage==3) {
            if(y>=py+ph/2+15 && y<=py+ph/2+37 && x>=px+34 && x<=px+56) {
                installer_format_confirmed=!installer_format_confirmed; ui_dirty=1; return;
            }
            if(y>=action_y && y<=action_y+40) {
                if(x<px+150) { installer_stage=2; ui_dirty=1; return; }
                if(x>=px+pw-150 && w12_setup_has_disk() && installer_format_confirmed) {
                    installer_stage=4; installer_progress=0; installer_progress_text[0]=0;
                    w12_setup_set_locale((uint8_t)installer_language,(uint8_t)installer_keyboard,(uint8_t)installer_region);
                    ui_dirty=1; cursor_drawn=0; draw_screen(); cursor_draw(); present_screen();
                    if(w12_setup_install()) {
                        installer_stage=6; installer_progress=100;
                        { const char *done="Installation complete. Remove the ISO and restart the VM."; unsigned i=0;
                          while(done[i] && i<sizeof(installer_progress_text)-1U){installer_progress_text[i]=done[i];i++;}
                          installer_progress_text[i]=0; }
                    } else {
                        const char *err=w12_setup_status(); unsigned i=0;
                        while(err[i]&&i<sizeof(installer_progress_text)-1){installer_progress_text[i]=err[i];i++;}
                        installer_progress_text[i]=0;
                        installer_stage=4;
                    }
                    ui_dirty=1; return;
                }
            }
            return;
        }
        if(installer_stage==4) {
            if(y>=action_y && y<=action_y+40) {
                if(x<px+150) { installer_stage=3; installer_progress_text[0]=0; ui_dirty=1; return; }
                if(x>=px+pw-190 && w12_setup_has_disk()) {
                    installer_stage=5; installer_progress=0; installer_progress_text[0]=0;
                    w12_setup_set_locale((uint8_t)installer_language,(uint8_t)installer_keyboard,(uint8_t)installer_region);
                    ui_dirty=1; cursor_drawn=0; draw_screen(); cursor_draw(); present_screen();
                    if(w12_setup_install()) {
                        installer_stage=6; installer_progress=100;
                        { const char *done="Installation complete. Remove the ISO and restart the VM."; unsigned i=0;
                          while(done[i] && i<sizeof(installer_progress_text)-1U){installer_progress_text[i]=done[i];i++;}
                          installer_progress_text[i]=0; }
                    } else {
                        const char *err=w12_setup_status(); unsigned i=0;
                        while(err[i]&&i<sizeof(installer_progress_text)-1){installer_progress_text[i]=err[i];i++;}
                        installer_progress_text[i]=0;
                        installer_stage=4;
                    }
                    ui_dirty=1; return;
                }
            }
            return;
        }
        return;
    }
    if(oobe_mode) {
        int px=36, py=62, pw=(int)screen_w-72, ph=(int)screen_h-124;
        int action_y=py+ph-58;
        if(oobe_stage==0) {
            if(y>=py+140 && y<=py+170 && x>=px+34 && x<=px+394) {
                installer_language=!installer_language;
                if(installer_language) installer_keyboard=1; else installer_keyboard=0;
                ui_dirty=1; return;
            }
            if(y>=py+178 && y<=py+208 && x>=px+34 && x<=px+394) {
                installer_region=!installer_region; ui_dirty=1; return;
            }
            if(y>=py+216 && y<=py+246 && x>=px+34 && x<=px+394) {
                installer_keyboard=!installer_keyboard; ui_dirty=1; return;
            }
            if(y>=action_y && y<=action_y+40 && x>=px+pw-190) {
                oobe_stage=1; ui_dirty=1; return;
            }
            return;
        }
        if(oobe_stage==1) {
            if(y>=action_y && y<=action_y+40) {
                if(x<px+150) { oobe_stage=0; ui_dirty=1; return; }
                if(x>=px+pw-190) { oobe_stage=2; ui_dirty=1; return; }
            }
            return;
        }
        if(oobe_stage==2) {
            if(y>=py+160 && y<=py+184 && x>=px+34 && x<=px+56) {
                oobe_privacy_local=!oobe_privacy_local; ui_dirty=1; return;
            }
            if(y>=action_y && y<=action_y+40) {
                if(x<px+150) { oobe_stage=1; ui_dirty=1; return; }
                if(x>=px+pw-190) { oobe_stage=3; ui_dirty=1; return; }
            }
            return;
        }
        if(oobe_stage==3 && y>=action_y && y<=action_y+42 && x>=px+pw/2-110 && x<=px+pw/2+110) {
            w12_setup_set_locale((uint8_t)installer_language,(uint8_t)installer_keyboard,(uint8_t)installer_region);
            if(w12_setup_finish_oobe(oobe_username,(uint8_t)oobe_privacy_local)) {
                unsigned u=0; while(oobe_username[u] && u<sizeof(session_username)-1U) { session_username[u]=oobe_username[u]; u++; }
                session_username[u]=0;
                oobe_mode=0; logged_in=1; boot_splash=0; ui_dirty=1;
            } else {
                oobe_stage=2;
                ui_dirty=1;
            }
            return;
        }
        return;
    }
    if(boot_splash || restart_screen || shutdown_screen) return;
    if(!logged_in) {
        int cx=(int)screen_w/2, cy=(int)screen_h/2;
        if(x>=cx-70&&x<=cx+70&&y>=cy+82&&y<=cy+128) { logged_in=1; ui_dirty=1; }
        return;
    }
    if(start_open) {
        int my=(int)screen_h-46-285;
        if(x>=18&&x<=248) {
            if(y>=my+42&&y<my+69) open_app(APP_EDGRE);
            else if(y>=my+73&&y<my+100) open_app(APP_FILES);
            else if(y>=my+104&&y<my+131) { open_app(APP_EDGRE); set_address("W12://STORE"); }
            else if(y>=my+135&&y<my+162) open_app(APP_TASKMGR);
            else if(y>=my+166&&y<my+193) open_app(APP_EDGRE), set_address("W12://DOWNLOADS");
            else if(y>=my+197&&y<my+222) {
                if(x>=28 && x<133 && calc_installed) launch_exr(APP_CALC);
                else if(x>=148 && x<253 && note_installed) launch_exr(APP_NOTEPAD);
                else { start_open=0; ui_dirty=1; }
            }
            else if(y>=my+225&&y<my+250&&cleaner_installed) launch_exr(APP_CLEANER);
            else if(y>=my+253&&y<my+278) {
                if(x<130) { logged_in=0; active_app=APP_NONE; start_open=0; ui_dirty=1; }
                else open_app(APP_POWER);
            }
            else { start_open=0; ui_dirty=1; }
        } else { start_open=0; ui_dirty=1; }
        return;
    }
    if(y>=bar_y && x>=8 && x<120) { start_open=1; ui_dirty=1; return; }
    if(active_app!=APP_NONE) {
        if(x>=win_x+win_w-34&&x<=win_x+win_w&&y>=win_y&&y<win_y+35) { active_app=APP_NONE; address_focus=0; ui_dirty=1; return; }
        if(y>=win_y&&y<win_y+35) { dragging=1; drag_dx=x-win_x; drag_dy=y-win_y; return; }
        if(active_app==APP_EDGRE) {
            int ax=win_x+16, ay=win_y+50, aw=win_w-32, py=ay+50;
            if(y>=ay+6&&y<=ay+31&&x>=ax+4&&x<ax+29) { history_back(); return; }
            if(y>=ay+6&&y<=ay+31&&x>=ax+32&&x<ax+57) { history_forward(); return; }
            if(y>=ay+6&&y<=ay+31&&x>=ax+87&&x<ax+aw-70) { address_focus=1; ui_dirty=1; return; }
            if(y>=ay+6&&y<=ay+31&&x>=ax+aw-68) { browser_go(); return; }
            if(starts_with(address,"W12://STORE")) {
                if(y>=py+76&&y<=py+107&&x>=ax+22&&x<=ax+330) { download_app(APP_CALC); return; }
                if(y>=py+115&&y<=py+146&&x>=ax+22&&x<=ax+330) { download_app(APP_NOTEPAD); return; }
                if(y>=py+154&&y<=py+185&&x>=ax+22&&x<=ax+390) { download_app(APP_CLEANER); return; }
            } else if(starts_with(address,"W12://DOWNLOADS")) {
                if(y>=py+70&&y<=py+97&&x>=ax+aw-185) { if(downloaded_calc&&!calc_installed) install_app(APP_CALC); return; }
                if(y>=py+108&&y<=py+135&&x>=ax+aw-185) { if(downloaded_note&&!note_installed) install_app(APP_NOTEPAD); return; }
                if(y>=py+146&&y<=py+173&&x>=ax+aw-185) { if(downloaded_cleaner&&!cleaner_installed) install_app(APP_CLEANER); return; }
            } else if(starts_with(address,"W12://WELCOME")) {
                if(y>=py+125&&y<=py+159) {
                    if(x<ax+215) { load_page("W12://STORE"); return; }
                    if(x<ax+410) { load_page("W12://DOWNLOADS"); return; }
                }
                if(y>=py+170&&y<=py+204) { load_page("W12://BOUNCE"); start_bounce(); return; }
            } else if(starts_with(address,"W12://BOUNCE")) {
                if(y>=py+130&&y<=py+165) { start_bounce(); ui_dirty=1; return; }
            }
        } else if(active_app==APP_FILES) {
            int row_y=win_y+52+65;
            int row=(y-row_y)/36;
            if(row>=0&&row<8&&y>=row_y-5&&y<row_y+8*36) { open_file_item(row); return; }
        } else if(active_app==APP_FORMAT) {
            int fx=win_x+24, fy=win_y+58;
            if(y>=fy+238 && y<=fy+276) {
                if(x>=fx && x<=fx+118) {
                    active_app=APP_NONE; ui_dirty=1; return;
                }
                if(x>=fx+135 && x<=fx+465) {
                    if(!w12_setup_has_disk()) {
                        const char *m="No IDE/ATA disk detected."; unsigned i=0;
                        while(m[i]&&i<sizeof(format_status)-1){format_status[i]=m[i];i++;}
                        format_status[i]=0; ui_dirty=1; return;
                    }
                    if(w12_setup_reset_installation()) {
                        w12_setup_probe();
                        installer_mode=1; installer_stage=0;
                        installer_language=0; installer_keyboard=0; installer_region=0;
                        installer_terms_accepted=0; installer_data_acknowledged=0;
                        installer_format_confirmed=0; installer_progress=0;
                        oobe_mode=0;
                        logged_in=0; active_app=APP_NONE; start_open=0;
                        restart_screen=0; shutdown_screen=0; ui_dirty=1;
                        return;
                    } else {
                        const char *m=w12_setup_status(); unsigned i=0;
                        while(m[i]&&i<sizeof(format_status)-1){format_status[i]=m[i];i++;}
                        format_status[i]=0; ui_dirty=1; return;
                    }
                }
            }
            return;
        } else if(active_app==APP_TASKMGR) {
            if(y>=win_y+58+235&&y<=win_y+58+267&&x<=win_x+22+200) { bounce_active=0; ui_dirty=1; return; }
        } else if(active_app==APP_SETUP) {
            int sx=win_x+24, sy=win_y+58;
            if(y>=sy+184&&y<=sy+218&&x>=sx&&x<=sx+315) {
                if(!w12_setup_has_disk() || w12_setup_installed()) { setup_confirm=0; ui_dirty=1; return; }
                if(!setup_confirm) { setup_confirm=1; ui_dirty=1; return; }
                setup_confirm=0;
                ui_dirty=1;
                if(w12_setup_install()) refresh_installed_apps();
                ui_dirty=1;
                return;
            }
            if(y<sy+184 || y>sy+218 || x<sx || x>sx+315) {
                if(setup_confirm) { setup_confirm=0; ui_dirty=1; }
            }
            return;
        } else if(active_app==APP_POWER) {
            int x0=win_x+25,y0=win_y+65;
            if(x>=x0&&x<=x0+225&&y>=y0+85&&y<=y0+127) { restart_screen=1; restart_ticks=0; active_app=APP_NONE; start_open=0; ui_dirty=1; return; }
            if(x>=x0&&x<=x0+225&&y>=y0+140&&y<=y0+182) { shutdown_screen=1; active_app=APP_NONE; ui_dirty=1; return; }
        } else if(active_app==APP_CALC) {
            int cx=win_x+24, cy=win_y+65+105;
            int col=(x-cx)/85, row=(y-cy)/45;
            if(x>=cx&&x<cx+330&&y>=cy&&y<cy+180&&row>=0&&row<4) {
                if(row==0&&col==3) { calc_accum=calc_value; calc_op='+'; calc_pending=1; calc_value=0; }
                else if(row==1&&col==3) { calc_accum=calc_value; calc_op='-'; calc_pending=1; calc_value=0; }
                else if(row==2&&col==3) { if(calc_pending) { if(calc_op=='+') calc_value=calc_accum+calc_value; else if(calc_op=='-') calc_value=calc_accum-calc_value; } calc_pending=0; calc_op=0; }
                else if(row==3&&col==0) { calc_value=0; calc_accum=0; calc_pending=0; calc_op=0; }
                else if(row==3&&col==1) { calc_value=0; }
                else if(row<3&&col>=0&&col<3) { int digit=(row==0?7-col:row==1?4-col:1-col); if(calc_value<100000000) calc_value=calc_value*10+digit; }
                ui_dirty=1; return;
            }
        }
    }
    if(active_app==APP_NONE) {
        if(x>=20&&x<=100&&y>=20&&y<=95) { open_app(APP_EDGRE); load_page("W12://WELCOME"); return; }
        if(x>=20&&x<=100&&y>=100&&y<=180) { open_app(APP_FILES); return; }
        if(x>=20&&x<=105&&y>=180&&y<=260) { open_app(APP_RECYCLE); return; }
        if(x>=20&&x<=105&&y>=258&&y<=340) { open_app(APP_TASKMGR); return; }
        if(x>=20&&x<=105&&y>=337&&y<=418) { setup_confirm=0; w12_setup_probe(); open_app(APP_SETUP); return; }
    }
}

static char scancode_char(uint8_t sc, int shift) {
    static const char normal[59] = {
        0,27,'1','2','3','4','5','6','7','8','9','0','-','=','\b','\t',
        'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,'a','s',
        'd','f','g','h','j','k','l',';','\'','`',0,'\\','z','x','c','v','b',
        'n','m',',','.','/',0,'*',0,' '
    };
    static const char shifted[59] = {
        0,27,'!','@','#','$','%','^','&','*','(',')','_','+','\b','\t',
        'Q','W','E','R','T','Y','U','I','O','P','{','}','\n',0,'A','S',
        'D','F','G','H','J','K','L',':','"','~',0,'|','Z','X','C','V','B',
        'N','M','<','>','?',0,'*',0,' '
    };
    if(sc>=59) return 0;
    return shift?shifted[sc]:normal[sc];
}
static int shift_down=0, extended_key=0;
static void handle_key(uint8_t sc) {
    int release=sc&0x80;
    if(boot_splash || restart_screen || shutdown_screen) return;
    if(sc==0xE0) { extended_key=1; return; }
    sc&=0x7f;
    if(extended_key) {
        extended_key=0;
        if(release) return;
        if(sc==0x48) { mouse_y-=14; if(mouse_y<0)mouse_y=0; return; }
        if(sc==0x50) { mouse_y+=14; if(mouse_y>(int)screen_h-1)mouse_y=(int)screen_h-1; return; }
        if(sc==0x4B) { mouse_x-=14; if(mouse_x<0)mouse_x=0; return; }
        if(sc==0x4D) { mouse_x+=14; if(mouse_x>(int)screen_w-1)mouse_x=(int)screen_w-1; return; }
    }
    if(sc==0x2A||sc==0x36) { shift_down=!release; return; }
    if(release) return;
    if(installer_mode) {
        if(sc==0x1C && installer_stage==0) { installer_stage=1; installer_data_acknowledged=0; ui_dirty=1; }
        else if(sc==0x1C && installer_stage==1 && installer_data_acknowledged) { installer_stage=2; installer_terms_accepted=0; ui_dirty=1; }
        else if(sc==0x1C && installer_stage==2 && installer_terms_accepted) { installer_stage=3; w12_setup_probe(); ui_dirty=1; }
        return;
    }
    if(oobe_mode) {
        if(sc==0x1C) {
            if(oobe_stage<3) oobe_stage++;
            ui_dirty=1;
            return;
        }
        if(oobe_stage==1) {
            int n=0; char c=scancode_char(sc,shift_down);
            while(oobe_username[n]) n++;
            if(c=='\b') { if(n>0)oobe_username[n-1]=0; }
            else if(c>=32 && c<127 && n<23) { oobe_username[n]=c; oobe_username[n+1]=0; }
            ui_dirty=1;
        }
        return;
    }
    if(sc==0x01) { if(active_app!=APP_NONE) active_app=APP_NONE; else start_open=0; address_focus=0; ui_dirty=1; return; }
    if(!logged_in) { if(sc==0x1C) { logged_in=1; ui_dirty=1; } return; }
    if(active_app==APP_EDGRE && address_focus) {
        if(sc==0x1C) { browser_go(); return; }
        {
            char c=scancode_char(sc,shift_down);
            int n=0; while(address[n])n++;
            if(c=='\b') { if(n>0)address[n-1]=0; }
            else if(c && c>=32 && c<127 && n<90) { address[n]=c; address[n+1]=0; }
            ui_dirty=1;
        }
    } else if(active_app==APP_NOTEPAD) {
        if(sc==0x1C) { if(note_len<250){note_text[note_len++]='\n';note_text[note_len]=0;} }
        else { char c=scancode_char(sc,shift_down); if(c=='\b'){if(note_len>0)note_text[--note_len]=0;} else if(c>=32&&c<127&&note_len<250){note_text[note_len++]=c;note_text[note_len]=0;} }
        ui_dirty=1;
    }
}

static uint8_t mouse_packet[3];
static int mouse_packet_index=0;
static void process_mouse_byte(uint8_t b) {
    if(mouse_packet_index==0 && !(b&0x08)) return;
    mouse_packet[mouse_packet_index++]=b;
    if(mouse_packet_index==3) {
        int dx=(int)(int8_t)mouse_packet[1];
        int dy=-(int)(int8_t)mouse_packet[2];
        int oldx=mouse_x, oldy=mouse_y;
        int buttons=mouse_packet[0]&7;
        mouse_packet_index=0;
        if(!(mouse_packet[0]&0xC0)) { mouse_x+=dx; mouse_y+=dy; }
        if(mouse_x<0) mouse_x=0;
        if(mouse_y<0) mouse_y=0;
        if(mouse_x>(int)screen_w-1)mouse_x=(int)screen_w-1;
        if(mouse_y>(int)screen_h-1)mouse_y=(int)screen_h-1;
        if(dragging && (buttons&1)) {
            win_x=mouse_x-drag_dx; win_y=mouse_y-drag_dy;
            if(win_x<0) win_x=0;
            if(win_y<0) win_y=0;
            if(win_x+win_w>(int)screen_w)win_x=(int)screen_w-win_w;
            if(win_y+win_h>(int)screen_h-46)win_y=(int)screen_h-46-win_h;
            ui_dirty=1;
        }
        if((buttons&1) && !(mouse_buttons&1)) handle_click(mouse_x,mouse_y);
        if(!(buttons&1) && (mouse_buttons&1)) dragging=0;
        if(oldx!=mouse_x||oldy!=mouse_y) { if(dragging)ui_dirty=1; }
        mouse_buttons=buttons;
    }
}
static void poll_input(void) {
    int loops=0;
    while((inb(0x64)&1) && loops<64) {
        uint8_t status=inb(0x64), data=inb(0x60);
        if(status&0x20) process_mouse_byte(data);
        else handle_key(data);
        loops++;
    }
}
static void pause_briefly(void) {
    int i; for(i=0;i<5000;i++) __asm__ volatile("pause");
}

static void update_animations(void) {
    int i;
    if (bounce_active) {
        for(i=0;i<3;i++) {
            bounce_x[i]+=bounce_vx[i];
            bounce_y[i]+=bounce_vy[i];
            if(bounce_x[i]<0) { bounce_x[i]=0; bounce_vx[i]=-bounce_vx[i]; }
            if(bounce_y[i]<45) { bounce_y[i]=45; bounce_vy[i]=-bounce_vy[i]; }
            if(bounce_x[i]>=(int)screen_w-195) { bounce_x[i]=(int)screen_w-195; bounce_vx[i]=-bounce_vx[i]; }
            if(bounce_y[i]>=(int)screen_h-165) { bounce_y[i]=(int)screen_h-165; bounce_vy[i]=-bounce_vy[i]; }
        }
        ui_dirty=1;
    }
    if(cleaner_chaos) {
        chaos_counter++;
        chaos_seed = chaos_seed * 1103515245U + 12345U;
        ui_dirty=1;
    }
}

void kmain(void) {
    uint32_t frames=0;
    int installed_boot;
    uint8_t saved_language=0, saved_keyboard=0, saved_region=0;
    if (base_revision[2] != 0) for (;;) __asm__ volatile("pause");
    if (framebuffer_request.response == NULL || framebuffer_request.response->framebuffer_count < 1) for (;;) __asm__ volatile("pause");
    fb = framebuffer_request.response->framebuffers[0];
    if (fb == NULL || fb->address == NULL || fb->memory_model != LIMINE_FRAMEBUFFER_RGB || fb->bpp != 32) for (;;) __asm__ volatile("pause");
    screen_w=(uint32_t)fb->width; screen_h=(uint32_t)fb->height;
    if(screen_w<640||screen_h<400) for (;;) __asm__ volatile("pause");
    backbuffer_enabled=(screen_w<=BACKBUFFER_MAX_WIDTH && screen_h<=BACKBUFFER_MAX_HEIGHT);
    mouse_x=(int)(screen_w/2); mouse_y=(int)(screen_h/2);
    calc_installed=0; note_installed=0; cleaner_installed=0;
    installer_mode=command_line_has("mode=setup");
    installed_boot=command_line_has("mode=installed");
    installer_language=0; installer_keyboard=0; installer_region=0;
    if(installer_mode) { installer_stage=0; boot_splash=0; logged_in=0; }
    w12_pack_init((struct limine_module_response *)module_request.response);
    w12_ata_init();
    w12_setup_probe();
    w12_setup_set_progress_callback(setup_ui_progress);
    if(installed_boot) {
        boot_splash=0;
        if(w12_setup_load_locale(&saved_language,&saved_keyboard,&saved_region)) {
            installer_language=saved_language;
            installer_keyboard=saved_keyboard;
            installer_region=saved_region;
        }
        if(w12_setup_installed() && !w12_setup_oobe_done()) {
            oobe_mode=1; oobe_stage=0; oobe_privacy_local=1;
            oobe_username[0]=0; logged_in=0;
        } else {
            unsigned u=0;
            oobe_mode=0; logged_in=0; session_username[0]=0;
            if(!w12_setup_load_username(session_username,sizeof(session_username))) {
                const char *fallback="LOCAL SESSION USER";
                while(fallback[u] && u<sizeof(session_username)-1U) { session_username[u]=fallback[u]; u++; }
                session_username[u]=0;
            }
        }
    }
    refresh_installed_apps();
    init_mouse();
    draw_screen(); cursor_draw(); present_screen();
    for (;;) {
        int ox=mouse_x, oy=mouse_y;
        poll_input();
        frames++;
        if (boot_splash && frames % 12000U == 0) {
            boot_splash_ticks++;
            if (boot_splash_ticks >= 12) { boot_splash=0; ui_dirty=1; }
        }
        if (restart_screen && frames % 12000U == 0) {
            restart_ticks++;
            ui_dirty=1;
            if (restart_ticks >= 5) reset_session();
        }
        if (frames % 30000U == 0 && (bounce_active || cleaner_chaos)) update_animations();
        if(shutdown_screen) {
            if(ui_dirty) { cursor_drawn=0; draw_screen(); cursor_draw(); present_screen(); }
        } else if(ui_dirty) { cursor_drawn=0; draw_screen(); cursor_draw(); present_screen(); }
        else if(ox!=mouse_x||oy!=mouse_y) {
            int old_x=cursor_old_x, old_y=cursor_old_y;
            cursor_restore();
            cursor_draw();
            present_region(old_x,old_y,14,18);
            present_region(mouse_x,mouse_y,14,18);
        }
        pause_briefly();
    }
}
