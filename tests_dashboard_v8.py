#!/usr/bin/env python3
"""Régressions ciblées du widget Historique des alarmes V8."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent
flows = json.loads((ROOT / "node-red" / "flows_silo.json").read_text(encoding="utf-8"))
widget = next(n for n in flows if n.get("id") == "ui_alertes")
html = widget["format"]
checks = {
    "directive warn correctement fermée": "'sg-alertrow--warn':a.type=='warn'," in html,
    "filtre toutes": "filterMode==='all'" in html,
    "filtre en attente": "filterMode==='pending'" in html and "{acquittee:0}" in html,
    "filtre acquittées": "filterMode==='acked'" in html and "{acquittee:1}" in html,
    "bouton acquitter conservé": "alarme/acquitter" in html,
    "limite de 100 alarmes conservée": any(n.get("id") == "f_history_query" and "limit=100" in n.get("func", "") for n in flows),
}
for label, ok in checks.items():
    print(("OK" if ok else "ECHEC") + " - " + label)
if not all(checks.values()):
    raise SystemExit(1)
print(f"\n{sum(checks.values())}/{len(checks)} contrôles dashboard réussis.")
