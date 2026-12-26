#!/usr/bin/env node
/** Tests comportementaux ciblés des fonctions Node-RED, sans broker ni matériel. */
const fs = require('fs');
const vm = require('vm');
const assert = require('assert');
const FLOWS = ['node-red/flows_silo.json', 'tests/docker/nodered_data/flows.json', 'tests/docker/flows_postgresql_sauvegarde.json'];
let functions = {};

function chargerFlow(fichier) {
  const flowNodes = JSON.parse(fs.readFileSync(fichier, 'utf8'));
  const types = new Set(flowNodes.map(n => n.type));
  for (const n of flowNodes) assert(!types.has(n.id), `${fichier} : l'ID ${n.id} est aussi un type, Node-RED y voit une dépendance circulaire`);
  for (const n of flowNodes) if (n.wires) assert.strictEqual(n.z, 'tab_silo', `${fichier} : nœud ${n.id} hors de l'onglet, il ne serait pas exécuté`);
  functions = Object.fromEntries(flowNodes.filter(n => n.type === 'function').map(n => [n.name, n.func]));
}

function run(name, msg, options = {}) {
  const store = { ...(options.flow || {}) };
  const globalStore = { ...(options.global || {}) };
  const ctx = {
    msg,
    flow: { get: k => store[k], set: (k, v) => { store[k] = v; } },
    global: { get: k => globalStore[k], set: (k, v) => { globalStore[k] = v; } },
    node: { warn() {}, error() {}, status() {} },
    env: { get: () => undefined },
    Date, Math, Number, String, Object, Array, JSON,
  };
  const output = vm.runInNewContext(`(function(msg){ ${functions[name]} })(msg)`, ctx);
  return { output, flow: store, global: globalStore };
}

// La 2e sortie porte la résolution d'alerte : on ne garde que la mesure.
const mesureDe = r => Array.isArray(r.output) ? r.output[0] : r.output;
const brut = x => JSON.parse(JSON.stringify(x));

// Enchaîne validation -> IA -> décision en conservant l'état du flow entre les appels.
function silo(modele) {
  let store = {};
  const global = { modele_ia: modele };
  const appel = (nom, msg = {}) => { const r = run(nom, msg, { flow: store, global }); store = r.flow; return r; };
  appel('Initialisation');
  return {
    appel,
    etat: () => store,
    mesure(temperature, humidite, niveau, mq2 = {}) {
      const m = mesureDe(appel('Valider la mesure', { payload: { temperature, humidite, niveau, ...mq2 } }));
      if (!m) return null;
      const o = appel('Décision (seuils + mode)', appel("IA : classifier l'état", m).output).output;
      return {
        sorties: brut(o),
        cmd: Object.fromEntries(brut(o[0]).map(c => [c.topic.split('/').pop(), c.payload])),
        alertes: brut(o[1]).map(a => a.payload.message),
        sql: o[2].params ? brut(o[2].params) : ['temperature', 'humidite', 'niveau', 'classe_ia'].map(k => brut(o[2].payload)[k]),
      };
    },
  };
}

for (const fichier of FLOWS) {
chargerFlow(fichier);
assert(functions['Valider la mesure'], 'Fonction validation absente');
let r = run('Valider la mesure', { payload: { temperature: 24.5, humidite: 55, niveau: 42 } });
assert.deepStrictEqual(JSON.parse(JSON.stringify(mesureDe(r).mesure)), { t: 24.5, h: 55, n: 42 });
assert(r.flow.derniereMesure, 'Une mesure valide doit rafraîchir le watchdog');
r = run('Valider la mesure', { payload: { temperature: 24.5, humidite: 55 } }, { flow: { derniereMesure: 123 } });
assert.deepStrictEqual(brut(mesureDe(r).mesure), { t: 24.5, h: 55, n: null }, 'Une mesure partielle doit garder ses valeurs valides');
assert.notStrictEqual(r.flow.derniereMesure, 123, 'Une mesure partielle doit rafraîchir le watchdog');
r = run('Valider la mesure', { payload: { temperature: 99, humidite: 55, niveau: 42 } });
assert.strictEqual(mesureDe(r).mesure.t, null, 'Température hors plage doit être écartée');
r = run('Valider la mesure', { payload: { temperature: null, humidite: 'x', niveau: 200 } }, { flow: { derniereMesure: 123 } });
assert.strictEqual(r.output, null, 'Une trame sans valeur valide doit être rejetée');
assert.strictEqual(r.flow.derniereMesure, 123, 'Une trame rejetée ne doit pas rafraîchir le watchdog');

r = run('Commande manuelle', { topic: 'ventilateur', payload: 'on' }, { flow: { mode: 'auto', commande: { ventilateur: 'off' }, alarme: { critique: false } } });
assert.strictEqual(r.output[0], null, 'La commande manuelle doit être bloquée hors mode manuel');
r = run('Commande manuelle', { topic: 'ventilateur', payload: 'off' }, { flow: { mode: 'manuel', commande: { ventilateur: 'on' }, alarme: { critique: true } } });
assert.strictEqual(r.output[0], null, 'Une alarme critique doit empêcher de couper la ventilation');
r = run('Commande manuelle', { topic: 'ventilateur', payload: 'on' }, { flow: { mode: 'manuel', commande: { ventilateur: 'off' }, alarme: { critique: false } } });
assert.strictEqual(r.output[0].payload, 'on', 'Commande valide en mode manuel doit être transmise');

r = run('Réglages du programme', { topic: 'intervalle', payload: 1 }, { flow: { prog: { intervalle: 10, duree: 2 } } });
assert.strictEqual(r.output.payload.type, 'warn', 'Réglage hors limite doit être signalé en avertissement');
r = run('Réglages du programme', { topic: 'intervalle', payload: 15 }, { flow: { prog: { intervalle: 10, duree: 2 } } });
assert.strictEqual(r.flow.prog.intervalle, 15, 'Intervalle valide doit être sauvegardé');

const tree = JSON.parse(fs.readFileSync('ia/modele_ia.json', 'utf8'));
r = run("IA : classifier l'état", { mesure: { t: 23, h: 50 } }, { global: { modele_ia: tree } });
assert(['normal', 'probleme', 'critique'].includes(r.output.classe), 'Classifieur doit produire une classe autorisée');
r = run("IA : classifier l'état", { mesure: { t: null, h: 50 } }, { global: { modele_ia: tree } });
assert.strictEqual(r.output.classe, 'inconnu', 'Classifieur doit refuser une mesure manquante');

// --- Panne d'un capteur : la protection température reste active ---
const FORCE = { led: 'rouge', buzzer: 'on', trappe: 'ouverte', ventilateur: 'on' };
for (const [h, n] of [[50, null], [null, 50], [null, null]]) {
  const d = silo(tree).mesure(40, h, n);
  assert.deepStrictEqual(d.cmd, FORCE, 'Surchauffe avec capteur en panne : sécurité attendue');
  assert.deepStrictEqual(d.sql.slice(0, 3), [40, h, n], 'La valeur manquante doit être enregistrée à null');
}
let s = silo(tree);
s.mesure(40, 50, 50);
assert.deepStrictEqual(s.mesure(null, 50, 50).cmd, {}, 'Perdre la température en pleine alerte ne doit pas lever le forçage');
assert.strictEqual(s.etat().commande.ventilateur, 'on');

s = silo(tree);
const messages = [1, 2, 3, 4].map(() => s.mesure(20, 50, null).alertes);
assert.deepStrictEqual(messages, [[], [], ['Capteur en défaut : niveau'], []], 'Une seule alerte, à la 3e mesure invalide');
assert.deepStrictEqual(s.mesure(20, 50, 50).alertes, ['Capteur rétabli : niveau']);

// --- Fin d'alerte critique : retour à l'état normal du mode ---
for (const avant of [{ trappe: 'fermee', ventilateur: 'off' }, { trappe: 'fermee', ventilateur: 'on' }]) {
  s = silo(tree);
  s.mesure(20, 50, 50);
  s.appel('Changer de mode', { payload: 'manuel' });
  s.appel('Commande manuelle', { topic: 'ventilateur', payload: avant.ventilateur });
  s.mesure(40, 50, 50);
  s.mesure(34.5, 50, 50);
  assert.strictEqual(s.etat().commande.trappe, 'ouverte', "L'hystérésis doit maintenir le forçage");
  s.mesure(20, 50, 50);
  const { trappe, ventilateur } = s.etat().commande;
  assert.deepStrictEqual({ trappe, ventilateur }, avant, "Mode manuel : l'état choisi par l'opérateur doit être rétabli");
}
for (const [finDeCycle, trappe, ventilateur] of [[true, 'fermee', 'off'], [false, 'ouverte', 'on']]) {
  s = silo(tree);
  s.mesure(20, 50, 50);
  s.appel('Changer de mode', { payload: 'programme' });
  s.appel('Planificateur (mode programmé)');
  s.mesure(40, 50, 50);
  if (finDeCycle) s.etat().prog.debut -= 3 * 60000;
  s.appel('Planificateur (mode programmé)');
  assert.strictEqual(s.etat().commande.ventilateur, 'on', 'Ventilation maintenue pendant la température critique');
  s.mesure(20, 50, 50);
  assert.strictEqual(s.etat().commande.trappe, trappe, 'Mode programmé : trappe selon le cycle');
  assert.strictEqual(s.etat().commande.ventilateur, ventilateur, 'Mode programmé : ventilateur selon le cycle');
}
s = silo(tree);
s.mesure(40, 50, 50);
assert.deepStrictEqual(s.mesure(20, 50, 50).cmd, { led: 'vert', buzzer: 'off', trappe: 'fermee', ventilateur: 'off' }, 'Mode auto : tout doit revenir au repos');

// --- Reconnexion de l'ESP32 après un repli critique ---
const REPLI = { ...FORCE, repli: 'critique' };
const ordres = r => Object.fromEntries(brut(r.output[2]).map(c => [c.topic.split('/').pop(), c.payload]));
s = silo(tree);
s.mesure(20, 50, 50);
s.appel('Changer de mode', { payload: 'manuel' });
s.mesure(40, 50, 50);
assert.deepStrictEqual(ordres(s.appel('État réel des actionneurs', { payload: REPLI })), {}, 'Alerte toujours en cours : le forçage continue');
s.mesure(20, 50, 50);   // fin d'alerte pendant la coupure : ordres perdus
assert.deepStrictEqual(ordres(s.appel('État réel des actionneurs', { payload: REPLI })),
  { trappe: 'fermee', ventilateur: 'off', led: 'vert', buzzer: 'off' }, "Alerte terminée : l'état normal doit être renvoyé");
assert.strictEqual(s.etat().commande.ventilateur, 'off');
assert(!('repli' in s.etat().commande), "Le drapeau de repli n'est pas une commande");
s = silo(tree);
assert.deepStrictEqual(ordres(s.appel('État réel des actionneurs', { payload: { trappe: 'ouverte', ventilateur: 'on', led: 'vert', buzzer: 'off' } })), {}, 'Retour ordinaire : aucun ordre');

// --- Retour des mesures : l'alerte de perte est résolue, avec le même texte que celui du watchdog ---
r = run('Aucune mesure depuis 30 s ?', {}, { flow: { derniereMesure: Date.now() - 31000 } });
const perte = r.output.payload.message;
r = run('Valider la mesure', { payload: { temperature: 20, humidite: 50, niveau: 50 } }, { flow: { capteursPerdus: true } });
assert.deepStrictEqual(brut(r.output[1].params || r.output[1].payload.resoudre), [perte], 'La résolution doit viser le message du watchdog');
assert.strictEqual(r.flow.capteursPerdus, false);
assert.strictEqual(run('Valider la mesure', { payload: { temperature: 20, humidite: 50, niveau: 50 } }).output[1], null, 'Aucune résolution sans perte préalable');

// --- Acquittement des alarmes ---
r = run('Acquitter une alarme', { payload: { id: '12', acquittee_par: ' Ali ' } });   // PostgreSQL renvoie les BIGINT en texte
assert.deepStrictEqual(r.output[0].params ? brut(r.output[0].params) : [r.output[0].payload.acquittee_par, r.output[0].payload.id], ['Ali', 12], 'Opérateur et ID doivent être transmis en paramètres');
if (r.output[0].query) assert(/acquittee = FALSE$/.test(r.output[0].query), 'Une alarme déjà acquittée ne doit pas être modifiée');
for (const payload of [{ id: 12, acquittee_par: '  ' }, { id: 12 }, { id: 'x', acquittee_par: 'Ali' }, { id: 0, acquittee_par: 'Ali' }, { id: 1, acquittee_par: 'a'.repeat(81) }]) {
  assert.strictEqual(run('Acquitter une alarme', { payload }).output[0], null, 'Acquittement invalide refusé');
}
r = run('Gérer les alertes', { payload: { type: 'danger', message: 'Test' } });
assert.deepStrictEqual(r.output[0].params ? brut(r.output[0].params) : Object.values(brut(r.output[0].payload.alertes[0])), ['danger', 'Test']);
assert.strictEqual(run('Gérer les alertes', { payload: { type: 'autre', message: 'Test' } }).output, null, 'Type inconnu refusé');

// --- Serveur distant : file d'attente HTTP et commandes du site web (flow relié à l'API) ---
if (functions["File d'envoi vers l'API"]) {
  assert(!JSON.parse(fs.readFileSync(fichier, 'utf8')).some(n => /mysql/i.test(n.type)), "Tout doit passer par l'API, sans accès MySQL direct");
  s = silo(tree);
  const envoyer = msg => s.appel("File d'envoi vers l'API", msg).output;
  const repondre = (envoi, statusCode, payload) => s.appel("Réponse de l'API", { ...envoi, statusCode, payload }).output;
  const un = envoyer({ payload: { temperature: 1 } });
  assert.strictEqual(un.payload.temperature, 1);
  assert(un.url.endsWith('/insert.php') && un.headers['X-API-Key'], 'URL et clé API attendues');
  assert.strictEqual(envoyer({ payload: { temperature: 2 } }), null, 'Un seul envoi à la fois');
  let rep = repondre(un, 'ECONNREFUSED', 'erreur');
  assert.strictEqual(rep[3].payload.type, 'danger', 'La panne du serveur doit être signalée');
  assert.strictEqual(s.etat().apiFile.length, 2, "Rien n'est perdu pendant la panne");
  assert.strictEqual(envoyer({ payload: { temperature: 3 } }), null, 'En panne, seul le tick réessaie');
  s.etat().apiFile[0].t -= 60000;
  const essai = envoyer({ topic: 'tick' });
  assert.strictEqual(essai.payload.temperature, 1, "L'ordre est conservé");
  assert(essai.payload.age_s >= 60, "L'ancienneté doit être transmise");
  assert.strictEqual(repondre(essai, 500, null)[3], null, 'Une seule alerte par panne');
  rep = repondre(envoyer({ topic: 'tick' }), 200, { ok: true, commandes: [] });
  assert.strictEqual(rep[0].topic, 'suite');
  assert.strictEqual(rep[3].payload.type, 'info', 'Le retour du serveur doit être signalé');
  assert.strictEqual(envoyer(rep[0]).payload.temperature, 2, 'La file se vide dans l’ordre');

  // --- MQ-2 : la fumée ferme la trappe et coupe la ventilation, avant même la température ---
  const FUMEE = { gaz: 60, fumee: true }, AIR = { gaz: 12, fumee: false };
  const etat = () => { const c = s.etat().commande; return [c.led, c.buzzer, c.trappe, c.ventilateur]; };
  const CONFINE = ['rouge', 'on', 'fermee', 'off'], VENTILE = ['rouge', 'on', 'ouverte', 'on'];
  s = silo(tree);
  s.mesure(29, 50, 50, AIR);
  assert.deepStrictEqual(s.mesure(29, 50, 50, FUMEE).alertes, ['Fumée ou gaz détecté (MQ-2)']);
  assert.deepStrictEqual(etat(), CONFINE);
  s.mesure(40, 50, 50, FUMEE);
  assert.deepStrictEqual(etat(), CONFINE, 'La fumée passe avant la température critique');
  s.mesure(40, 50, 50, { gaz: null, fumee: null });
  assert.deepStrictEqual(etat(), CONFINE, 'Perdre le MQ-2 ne doit pas lever l\'alerte');
  s.mesure(40, 50, 50, AIR);
  assert.deepStrictEqual(etat(), VENTILE, 'Fumée finie, température critique : ventiler');
  s.mesure(20, 50, 50, AIR);
  assert.deepStrictEqual(etat(), ['vert', 'off', 'fermee', 'off']);
  // Fumée seule, sans aucun autre capteur
  s = silo(tree);
  s.mesure(null, null, null, FUMEE);
  assert.deepStrictEqual(etat(), CONFINE, 'La fumée doit être traitée même sans autre mesure');
  // Mode manuel : commande refusée, puis état de l'opérateur rétabli
  s = silo(tree);
  s.mesure(20, 50, 50, AIR);
  s.appel('Changer de mode', { payload: 'manuel' });
  s.appel('Commande manuelle', { topic: 'ventilateur', payload: 'on' });
  s.mesure(20, 50, 50, FUMEE);
  assert.strictEqual(s.appel('Commande manuelle', { topic: 'ventilateur', payload: 'on' }).output[0], null, 'Ventiler pendant une fumée doit être refusé');
  assert.deepStrictEqual(etat(), CONFINE);
  s.mesure(20, 50, 50, AIR);
  assert.deepStrictEqual(etat(), ['vert', 'off', 'fermee', 'on'], 'Mode manuel rétabli');
  // Mode programmé : aucun cycle pendant la fumée
  s = silo(tree);
  s.mesure(20, 50, 50, FUMEE);
  s.appel('Changer de mode', { payload: 'programme' });
  assert.strictEqual(s.appel('Planificateur (mode programmé)').output[0], null);
  assert.deepStrictEqual(etat(), CONFINE);
  // Préchauffage sans alerte ; capteur absent signalé une seule fois ; ancien ESP32 sans MQ-2 ignoré
  s = silo(tree);
  for (let i = 0; i < 5; i++) assert.deepStrictEqual(s.mesure(20, 50, 50, { gaz: 70, fumee: null }).alertes, []);
  assert.deepStrictEqual([1, 2, 3, 4].map(() => s.mesure(20, 50, 50, { gaz: null, fumee: null }).alertes.length), [0, 0, 1, 0]);
  s = silo(tree);
  for (let i = 0; i < 5; i++) assert.deepStrictEqual(s.mesure(20, 50, 50).alertes, []);

  let o;
  // --- Capteur absent : ni vieille valeur, ni « État normal », ni faux point sur le graphique ---
  s = silo(tree);
  s.mesure(20, 50, 50);
  s.mesure(null, 50, 50); s.mesure(null, 50, 50);
  o = s.mesure(null, 50, 50).sorties;
  assert.deepStrictEqual(o[10], { payload: 0, texte: 'absent' });
  assert.strictEqual(o[3], null, 'Aucun point sur le graphique');
  assert.deepStrictEqual(o[6], { payload: 'Capteur absent : température', couleur: 'orange' });
  o = s.mesure(21, 50, 50).sorties;
  assert.deepStrictEqual([o[10], o[6].payload], [{ payload: 21, texte: '21.0' }, 'État normal']);

  // Commande web en mode auto : manuel temporaire, puis retour au mode précédent
  s = silo(tree);
  s.mesure(20, 50, 50);
  const web = cmd => s.appel("Commandes de l'interface web", { payload: [cmd] }).output;
  o = web({ actionneur: 'ventilateur', etat: 'on' });
  assert.deepStrictEqual(brut(o[0]), [{ topic: 'ventilateur', payload: 'on' }]);
  assert.strictEqual(s.appel('Commande manuelle', o[0][0]).output[0].payload, 'on');
  assert.deepStrictEqual(s.mesure(20, 50, 50).cmd, {}, 'Les mesures ne doivent pas annuler la commande web');
  assert.strictEqual(s.appel('Fin du mode manuel web').output, null);
  s.etat().manuelWeb.fin = Date.now() - 1;
  o = s.appel('Fin du mode manuel web').output;
  assert.strictEqual(o.payload, 'auto');
  s.appel('Changer de mode', o);
  assert.deepStrictEqual(s.mesure(20, 50, 50).cmd, { ventilateur: 'off' }, 'Retour au fonctionnement automatique');
  web({ actionneur: 'trappe', etat: 'ouverte' });
  s.appel('Changer de mode', { payload: 'manuel' });
  assert.strictEqual(s.etat().manuelWeb, null, 'Le choix fait sur Node-RED est définitif');
  assert.strictEqual(web({ actionneur: 'trappe', etat: 'on' }), null, 'Commande web invalide refusée');
}

console.log(`OK: ${fichier} (validation, capteur en panne, fin d'alerte critique, manuel, programme, IA).`);
}
