#!/usr/bin/env python3
"""Contrôles statiques de cohérence Smart Grain Silo. Aucun matériel requis."""
import csv, json, pathlib, re, sys, shutil, subprocess, tempfile
ROOT = pathlib.Path(__file__).resolve().parent
FLOW = ROOT / 'node-red' / 'flows_silo.json'
MODEL = ROOT / 'ia' / 'modele_ia.json'
DATA = ROOT / 'ia' / 'dataset_silo.csv'
SCHEMA = ROOT / 'base_de_donnees' / 'schema.sql'

def check(condition, message):
    if not condition: raise AssertionError(message)

flow = json.loads(FLOW.read_text(encoding='utf-8'))
model = json.loads(MODEL.read_text(encoding='utf-8'))
ids = [n['id'] for n in flow]
check(len(ids) == len(set(ids)), 'IDs Node-RED dupliqués')
known = set(ids)
for n in flow:
    for wire_group in n.get('wires', []):
        for target in wire_group:
            check(target in known, f"Cible de fil inconnue: {n.get('name')} -> {target}")
funcs = [n for n in flow if n.get('type') == 'function']
check(len(funcs) >= 10, 'Fonctions Node-RED attendues manquantes')
for n in funcs:
    check(isinstance(n.get('func', ''), str), f"Code function absent: {n.get('name')}")
# Si Node.js est installé, contrôle la syntaxe JS de chaque function Node-RED.
if shutil.which('node'):
    with tempfile.TemporaryDirectory() as tmp:
        for i, n in enumerate(funcs):
            js = pathlib.Path(tmp) / f'node_red_function_{i}.js'
            js.write_text(n.get('func', ''), encoding='utf-8')
            result = subprocess.run(['node', '--check', str(js)], capture_output=True, text=True)
            check(result.returncode == 0, f"Syntaxe JS invalide ({n.get('name')}): {result.stderr}")

valid_classes = {'normal', 'probleme', 'critique'}
def walk(node, depth=0):
    check(depth < 100, 'Arbre IA trop profond/cyclique')
    if 'classe' in node:
        check(node['classe'] in valid_classes, 'Classe feuille invalide')
        check(isinstance(node.get('proba'), (int,float)) and 0 <= node['proba'] <= 1, 'Probabilité invalide')
        return
    check(node.get('variable') in {'temperature','humidite'}, 'Variable de split invalide')
    check(isinstance(node.get('seuil'), (int,float)), 'Seuil IA invalide')
    check('gauche' in node and 'droite' in node, 'Enfant IA manquant')
    walk(node['gauche'], depth+1); walk(node['droite'], depth+1)
walk(model['arbre'])
check(set(model.get('variables', [])) == {'temperature','humidite'}, 'Variables modèle incompatibles')
check('synthetiques' in model.get('source_donnees',''), 'Provenance synthétique absente')
with DATA.open(encoding='utf-8') as f:
    rows = list(csv.DictReader(f, delimiter=';'))
check(len(rows) >= 100, 'Dataset trop petit ou vide')
for r in rows:
    check(r['classe'] in valid_classes, 'Classe dataset invalide')
    check(-10 <= float(r['temperature']) <= 80, 'Température dataset hors plage capteur')
    check(0 <= float(r['humidite']) <= 100, 'Humidité dataset invalide')
sql = SCHEMA.read_text(encoding='utf-8').lower()
for table in ('mesures','alertes','etat_actionneurs','commandes'):
    check(re.search(r'create table if not exists\s+'+table+r'\b', sql), f'Table SQL absente: {table}')
if shutil.which('node'):
    result = subprocess.run(['node', str(ROOT / 'tests_node_red.js')], cwd=ROOT, capture_output=True, text=True)
    check(result.returncode == 0, 'Tests comportementaux Node-RED échoués: ' + result.stderr)
    print(result.stdout.strip())
else:
    print('INFO: Node.js absent, tests comportementaux Node-RED ignorés (installer Node.js pour les exécuter).')
print(f'OK: flow {len(flow)} nœuds / {len(funcs)} fonctions, arbre IA valide, {len(rows)} lignes dataset, 4 tables SQL.')
