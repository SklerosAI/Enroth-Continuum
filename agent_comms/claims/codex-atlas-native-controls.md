# Codex claim — Atlas native controls

- Owner: Codex subagent content_audit, assigned by MM7 owner.
- Branch: `codex/atlas-native-controls`, reused checkout from merged MM7 audit combat lane.
- Base: `9edde14dd`.
- Scope: `launcher/AtlasApp.swift`, optional pure lifecycle-policy Swift helper, `launcher/assemble.py` only for that source inclusion, focused launcher policy tests.
- Round bound: three thrusts: native menus/window eligibility; safe quit/close/reopen lifecycle; headless verification.
- Preserve `GameBuild.swift`, Atlas HTML, all title routing and recorder implementation. No installs or visible launches.
- Builds await parent resource slot. No MM6 checkout/profile/helper is touched.
- Status: complete; source verified at `4d9e1d46c`, scope released to parent for integration, 2026-11-24.
