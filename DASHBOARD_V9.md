# Traçabilité des acquittements – V9

## Nouveautés
- Lorsqu'un opérateur acquitte une alarme, le dashboard lui demande un nom ou identifiant (80 caractères maximum).
- Le flux Node-RED refuse un identifiant vide, trop long ou un ID d'alarme invalide.
- La valeur est enregistrée dans `alertes.acquittee_par`, avec `acquittee_le`.
- Le filtre d'alarmes V8 et l'historique des 100 dernières alarmes sont conservés.

## Limite de sécurité importante
Cette saisie assure une **traçabilité déclarative**, pas une authentification. N'importe quelle personne ayant accès au dashboard pourrait saisir le nom d'une autre personne. Ne l'utilisez pas comme preuve d'identité ni comme contrôle d'accès. Pour une vraie sécurité, placez Node-RED derrière un reverse proxy avec authentification, activez HTTPS, définissez des comptes nominatifs et limitez les droits d'accès au dashboard et à l'éditeur.

## Mise à jour
- Base neuve : utiliser `base_de_donnees/schema.sql` (la colonne `acquittee_par` est déjà présente).
- Base issue d'une ancienne version : vérifier que `alertes.acquittee_par VARCHAR(80)` et `alertes.acquittee_le DATETIME` existent avant de déployer le flow. Ne pas relancer `migration_alertes_v7.sql` si ces colonnes existent déjà.

## Test
Depuis la racine du projet :

```bash
python tests_dashboard_v9.py
```

Ce test vérifie le contrat du widget et du flow. Il ne remplace pas un test d'interface réel ni une authentification sécurisée.
