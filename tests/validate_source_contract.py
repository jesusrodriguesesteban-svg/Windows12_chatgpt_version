#!/usr/bin/env python3
"""Static assertions for Windows12 Build 08 boot, ATA, installer and UI contract."""
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
def read(rel): return (ROOT / rel).read_text(encoding='ascii')

ata = read('drivers/ata_pio.c')
assert 'static void io_delay(void)' in ata
assert '(void)inb(0x80)' in ata
assert 'bases[4]={0x1F0,0x1F0,0x170,0x170}' in ata
assert 'ctrls[4]={0x3F6,0x3F6,0x376,0x376}' in ata
assert 'selects[4]={0x00,0x10,0x00,0x10}' in ata
assert 'for(i=0;i<1000000U;i++)' in ata
assert 'ATA_SR_ERR|ATA_SR_DF' in ata
assert 'ATA_CMD_FLUSH          0xE7' in ata
write_fn = ata[ata.index('int w12_ata_write('):ata.index('int w12_ata_flush(')]
assert 'return 1;' in write_fn and 'w12_ata_flush' not in write_fn

fat = read('fs/fat32.c')
assert 'if(total>2U*1024U*1024U) spc=8;' in fat
fmt = fat[fat.index('int w12_fat32_format('):fat.index('static int add_dir_entry')]
assert 'for(i=0;i<fat_size*fats;i++)' in fmt
assert 'w12_ata_write(dev,part+reserved+i,1,zero)' in fmt
assert 'w12_ata_flush(dev)' in fmt
assert 'report_progress' in fmt
assert 'zero_batch' not in fmt

setup = read('installer/setup.c')
assert 'cmdline: mode=installed' in setup
assert 'LOCALE.CFG' in setup
assert 'OOBE.DONE' in setup
assert 'w12_setup_finish_oobe' in setup
assert 'Copying Windows12 kernel' in setup
assert 'Copying W12PACK.DAT cache' in setup
assert 'Installing Limine BIOS boot stages' in setup
assert 'FORMAT.EXR' in setup

main = read('kernel/main.c')
for token in ['draw_setup_wizard','draw_oobe_wizard','TRY LIVE MODE','INSTALL NOW',
              'CHOOSE WHAT TO INSTALL','LICENSE TERMS','SELECT A DRIVE OR PARTITION',
              'READY TO INSTALL','INSTALLING WINDOWS12','BUILD 08',
              'translate_ui','w12_setup_load_locale','w12_setup_oobe_done',
              'w12_setup_finish_oobe','w12_setup_load_username','present_region','backbuffer[']:
    assert token in main, token
assert 'installer_stage==6' in main
assert 'oobe_mode' in main and 'oobe_stage' in main
assert 'BEM-VINDO AO INSTALADOR DO WINDOWS12' in main
assert 'IDIOMA: PORTUGUES (BRASIL)' in main
assert 'SEU PERFIL SERA SALVO NESTE DISCO VIRTUAL.' in main
assert 'INSTALACAO CONCLUIDA. REMOVA A ISO E REINICIE A VM.' in main
assert 'SALVANDO IDIOMA E TECLADO...' in main
assert 'COPIANDO KERNEL DO WINDOWS12...' in main
assert 'COPIANDO CACHE W12PACK.DAT...' in main
assert 'PRIMEIRA CONFIGURACAO DO WINDOWS12' in main
assert 'BUILD 08' in main
assert 'Windows12_chatgpt_version - Build 08' in read('README.txt')

pack = read('kernel/pack.c')
assert 'W12_PACK_CACHE_CAPACITY' in pack and 'pack_entries' in pack and 'pack_is_ready' in pack
conf = read('limine.conf')
assert 'cmdline: mode=setup' in conf
exr = read('apps/exr.c')
assert 'p[5]>5' in exr and 'id>5' in exr
pack_builder = read('pack/make_pack.py')
assert "files['FORMAT.EXR'] = exr(5)" in pack_builder

print('PASS: Build 08 stable ATA PIO scan, Build 05 FAT32 format path, setup stages, PT-BR translation, OOBE persistence, FORMAT.EXR, W12PACK cache and double buffering.')
