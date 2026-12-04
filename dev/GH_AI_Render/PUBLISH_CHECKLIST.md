# GH AI Render — Pre-Publish Checklist

## Version Management
- [ ] Update `version` in `config.json` (strict semver: MAJOR.MINOR.PATCH)
- [ ] Update version string in any UI dialogs or About box
- [ ] Update hardcoded version string in SettingsDlg.rc (e.g., "GH AI Render v1.0.XX")
- [ ] Update catalog.json entry with new version number

## Pre-Build Environment
- [ ] **Check if ArchiCAD is running:**
  - If NOT running: Build directly to `C:\Program Files\GRAPHISOFT\Archicad 28\Add-Ons\Local\GH AI Renderer\` as admin
  - If running: Build to desktop, notify user to manually replace the add-on after closing ArchiCAD

## Build & Verification
- [ ] Clean build from scratch: `rm -rf build && cmake --build build --config Release`
- [ ] Verify built .apx has correct version string (UTF-8 probe)
- [ ] Verify MDID matches registered values (dev ID: 624117295, local ID: 3896723091)
- [ ] Run end-to-end test in ArchiCAD (install → test → uninstall)
- [ ] Test all features: render, settings, auto-render, manual render

## Code Quality
- [ ] No compiler warnings with /W4 /WX
- [ ] All includes necessary (no unused)
- [ ] No hardcoded paths or machine-specific values
- [ ] Error handling for all API calls
- [ ] Clean up debug logging

## Distribution
- [ ] Fresh PyInstaller exe rebuild with updated config.json version
- [ ] Hash-verify exe embeds correct packages/
- [ ] Test install from fresh machine (or clean Add-Ons folder)
- [ ] Verify app.py install/uninstall/update commands work
- [ ] Check icon renders correctly in manager UI

## Documentation
- [ ] Update release notes
- [ ] Update README with new version
- [ ] Verify any linked docs are current
