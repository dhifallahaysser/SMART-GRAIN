#!/usr/bin/env python3
"""Contrôles statiques des exemples de durcissement V10."""
from pathlib import Path
ROOT=Path(__file__).resolve().parent
nginx=(ROOT/'deployment/security/nginx-silo.conf').read_text(encoding='utf-8')
settings=(ROOT/'deployment/security/settings.js.snippet').read_text(encoding='utf-8')
guide=(ROOT/'deployment/security/README_SECURITE.md').read_text(encoding='utf-8')
checks={
 'redirection HTTP vers HTTPS':'return 301 https://' in nginx,
 'TLS 1.2/1.3 configuré':'ssl_protocols TLSv1.2 TLSv1.3' in nginx,
 'authentification proxy activée':'auth_basic ' in nginx and 'auth_basic_user_file' in nginx,
 'WebSocket pris en charge':'proxy_set_header Upgrade' in nginx,
 'adminAuth Node-RED documenté':'adminAuth:' in settings,
 'hash bcrypt par variable':'process.env.NODERED_ADMIN_HASH' in settings,
 'aucun mot de passe en clair':'password: "' not in settings,
 'absence de rôles métier explicitée':'pas des rôles métier' in guide,
 'risque MQTT anonyme documenté':'allow_anonymous true' in guide,
 'arrêt urgence matériel rappelé':"arrêt d'urgence matériel" in guide,
}
for label,ok in checks.items(): print(('OK' if ok else 'ECHEC')+' - '+label)
if not all(checks.values()): raise SystemExit(1)
print(f'\n{sum(checks.values())}/{len(checks)} contrôles V10 réussis.')
