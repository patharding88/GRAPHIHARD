# -*- mode: python ; coding: utf-8 -*-
# One-file Windows installer. catalog.json, packages/ and src/ are packed
# beside the app so a machine without Python can still install the tools.

a = Analysis(
    ['app.py'],
    pathex=[],
    binaries=[],
    datas=[
        ('catalog.json', '.'),
        ('packages', 'packages'),
        ('examples', 'examples'),
        ('src', 'src'),
    ],
    hiddenimports=['PIL.Image', 'PIL.ImageDraw', 'PIL.ImageTk'],
    hookspath=[],
    hooksconfig={},
    runtime_hooks=[],
    excludes=[],
    noarchive=False,
)
pyz = PYZ(a.pure)

exe = EXE(
    pyz,
    a.scripts,
    a.binaries,
    a.datas,
    [],
    name='GRAPHIHARD TOOLS',
    debug=False,
    bootloader_ignore_signals=False,
    strip=False,
    upx=False,
    console=False,
    disable_windowed_traceback=False,
    argv_emulation=False,
)
