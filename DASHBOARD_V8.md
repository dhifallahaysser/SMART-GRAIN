# Dashboard alarmes – V8

## Corrections
- Correction du guillemet manquant dans la classe CSS conditionnelle des alarmes `warn`.
- Ajout de trois filtres locaux : toutes les alarmes, en attente d’acquittement, acquittées.
- Compteur des alarmes en attente.
- Conservation de l’acquittement via le flux MQTT interne du dashboard et de l’historique MySQL limité aux 100 dernières entrées.

## Test de régression
Depuis la racine du projet :

```bash
python tests_dashboard_v8.py
```

Ce test vérifie la structure du widget et les éléments de filtrage. Il ne remplace pas un essai dans une instance Node-RED Dashboard réelle.
