#!/usr/bin/env python3
"""Tests statiques du flux de traçabilité des acquittements V9."""
import json
from pathlib import Path
ROOT = Path(__file__).resolve().parent
flows = json.loads((ROOT / 'node-red' / 'flows_silo.json').read_text(encoding='utf-8'))
widget = next(n for n in flows if n.get('id') == 'ui_alertes')['format']
ack = next(n for n in flows if n.get('id') == 'f_ack_alarm')['func']
api = (ROOT / 'version1_php_python/serveur_web/silo/api/acquitter.php').read_text(encoding='utf-8')
checks = {
    'saisie du nom opérateur': 'window.prompt' in widget,
    'annulation possible': 'operator === null' in widget,
    'identifiant vide refusé côté interface': "if (!operator)" in widget,
    'identifiant transmis avec ID alarme': "payload:{id:alarm.id, acquittee_par:operator}" in widget,
    'ID vérifié côté serveur': 'Number.isSafeInteger(id)' in ack,
    'nom opérateur obligatoire côté serveur': "if (!operator || operator.length > 80)" in ack,
    'nom opérateur sauvegardé en SQL': 'acquittee_par = ?' in api and 'payload: { id, acquittee_par: operator }' in ack,
    'condition anti double-acquittement': 'AND acquittee = 0' in api,
    'historique V8 conservé': "filterMode==='pending'" in widget and "filterMode==='acked'" in widget and 'sg-alertrow--warn' in widget,
    'acquittement protégé par la clé API': 'verifier_cle();' in api,
    'historique limité à 100': 'limit=100' in next(n for n in flows if n.get('id')=='f_history_query')['func'],
}
for label, ok in checks.items(): print(('OK' if ok else 'ECHEC') + ' - ' + label)
if not all(checks.values()): raise SystemExit(1)
print(f'\n{sum(checks.values())}/{len(checks)} contrôles V9 réussis.')
