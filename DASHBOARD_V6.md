# Dashboard SMART-GRAIN-SILO V6

Cette version améliore l'apparence des widgets existants du dashboard Node-RED sans modifier les topics MQTT, les règles de contrôle, les données MySQL ni les fonctions d'actionnement.

## Améliorations visuelles
- Bandeau d'état silo avec codes visuels vert / orange / rouge.
- Carte IA avec état de classification et confiance affichée uniquement si fournie.
- Journal des alertes avec compteur, styles par niveau et état vide explicite.
- Présentation responsive avec styles locaux aux widgets.
- Les trois graphiques existants (température, humidité, niveau), commandes de mode et export CSV sont conservés.

## Installation
1. Importer `node-red/flows_silo.json` dans Node-RED (Menu → Import → Clipboard / fichier).
2. Vérifier les nœuds de configuration MQTT et MySQL et les adapter à l'environnement.
3. Déployer puis ouvrir le dashboard Node-RED selon l'URL configurée par `node-red-dashboard`.
4. Vérifier les valeurs réelles et le comportement des commandes en simulation avant tout essai avec les moteurs.

## Limites
Ce patch est une amélioration d'interface, pas une validation de sécurité fonctionnelle. Le journal affiche les alertes reçues par le flow; il ne fournit pas encore de bouton d'acquittement, de persistance dédiée des alarmes ni de rapport d'historique filtrable. L'affichage de confiance dépend du champ `msg.confiance` produit par le flow. Tester sur une instance Node-RED réelle avant utilisation.
