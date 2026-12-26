#!/usr/bin/env python3
"""
================================================================
 Projet 19 – Smart Grain Silo : entraînement de l'IA de classification
================================================================
 Classe l'état du silo en 3 classes à partir de la température des grains
 et de l'humidité de l'air :
     normal    : conditions de stockage correctes
     probleme  : échauffement ou humidité élevée (surveillance)
     critique  : risque immédiat de dégradation des grains

 Modèle : arbre de décision (scikit-learn), exporté en JSON pour Node-RED.

 UTILISATION :
     pip install scikit-learn numpy
     python train_ia.py
 Fichiers produits (dans ce dossier) :
     dataset_silo.csv   jeu de données d'entraînement
     modele_ia.json     modèle lu par Node-RED
     rapport_ia.txt     précision, matrice de confusion, règles apprises

 Remplacer la génération du jeu de données par vos vraies mesures étiquetées
 (export Excel du tableau de bord + colonne « classe ») pour un modèle réel.
"""

import json
import os

import numpy as np
from sklearn.metrics import accuracy_score, classification_report, confusion_matrix
from sklearn.model_selection import train_test_split
from sklearn.tree import DecisionTreeClassifier, export_text

DOSSIER = os.path.dirname(os.path.abspath(__file__))
VARIABLES = ["temperature", "humidite"]
CLASSES = ["normal", "probleme", "critique"]
rng = np.random.default_rng(42)


# ---------------------------------------------------------------
# 1. Jeu de données simulé, étiqueté par des règles de stockage
#    (les capteurs réels ont du bruit : ±0,7 °C et ±3 % d'humidité)
# ---------------------------------------------------------------
def etiquette(t, h):
    if t > 35 or (t > 30 and h > 80):
        return "critique"
    if t > 25 or h > 70:
        return "probleme"
    return "normal"


N = 3000
t_reel = rng.uniform(10, 45, N)
h_reel = rng.uniform(30, 95, N)
y = np.array([etiquette(t, h) for t, h in zip(t_reel, h_reel)])
t_mesure = t_reel + rng.normal(0, 0.7, N)
h_mesure = np.clip(h_reel + rng.normal(0, 3, N), 0, 100)
X = np.column_stack([t_mesure, h_mesure]).round(1)

with open(os.path.join(DOSSIER, "dataset_silo.csv"), "w", encoding="utf-8") as f:
    f.write("temperature;humidite;classe\n")
    for (t, h), c in zip(X, y):
        f.write(f"{t};{h};{c}\n")

# ---------------------------------------------------------------
# 2. Entraînement et évaluation
# ---------------------------------------------------------------
X_train, X_test, y_train, y_test = train_test_split(X, y, test_size=0.25, random_state=42, stratify=y)
modele = DecisionTreeClassifier(max_depth=5, min_samples_leaf=20, random_state=42)
modele.fit(X_train, y_train)
y_pred = modele.predict(X_test)
precision = accuracy_score(y_test, y_pred)

rapport = []
rapport.append(f"Jeu de données : {N} mesures ({len(X_train)} entraînement, {len(X_test)} test)")
rapport.append(f"Précision sur le jeu de test synthétique : {precision * 100:.1f} %\n")
rapport.append("AVERTISSEMENT : données simulées et labels générés par règles. Ce score ne valide pas les performances sur un silo réel.\n")
rapport.append("Matrice de confusion (lignes = réel, colonnes = prédit) :")
rapport.append("            " + "  ".join(f"{c:>9}" for c in CLASSES))
for c, ligne in zip(CLASSES, confusion_matrix(y_test, y_pred, labels=CLASSES)):
    rapport.append(f"{c:>10}  " + "  ".join(f"{v:>9}" for v in ligne))
rapport.append("\n" + classification_report(y_test, y_pred, labels=CLASSES, zero_division=0))
rapport.append("Règles apprises :\n" + export_text(modele, feature_names=VARIABLES, decimals=1))
texte = "\n".join(rapport)
print(texte)
with open(os.path.join(DOSSIER, "rapport_ia.txt"), "w", encoding="utf-8") as f:
    f.write(texte)

# ---------------------------------------------------------------
# 3. Export de l'arbre en JSON (lu par la fonction « IA » de Node-RED)
# ---------------------------------------------------------------
arbre = modele.tree_
classes_modele = list(modele.classes_)


def noeud(i):
    if arbre.children_left[i] == -1:   # feuille
        valeurs = arbre.value[i][0]
        k = int(np.argmax(valeurs))
        return {"classe": classes_modele[k], "proba": round(float(valeurs[k] / valeurs.sum()), 3)}
    return {
        "variable": VARIABLES[arbre.feature[i]],
        "seuil": round(float(arbre.threshold[i]), 2),
        "gauche": noeud(arbre.children_left[i]),    # valeur <= seuil
        "droite": noeud(arbre.children_right[i]),   # valeur > seuil
    }


export = {"nom": "Arbre de décision – état du silo", "variables": VARIABLES, "classes": CLASSES,
          "precision": round(precision, 4), "source_donnees": "synthetiques_regles",
          "avertissement": "Score de test sur données synthétiques; ne représente pas une précision terrain.",
          "arbre": noeud(0)}
with open(os.path.join(DOSSIER, "modele_ia.json"), "w", encoding="utf-8") as f:
    json.dump(export, f, ensure_ascii=False, indent=1)
print(f"\nModèle enregistré : {os.path.join(DOSSIER, 'modele_ia.json')}")
