from pathlib import Path
R=Path(__file__).resolve().parent
sql=(R/'base_de_donnees/migration_securite_v11.sql').read_text(encoding='utf-8')
doc=(R/'SECURITE_AUTH_V11.md').read_text(encoding='utf-8')
checks={
 'table utilisateurs':'CREATE TABLE IF NOT EXISTS utilisateurs' in sql,
 'hash mot de passe':'password_hash VARCHAR(255)' in sql,
 'rôles limités':"ENUM('admin','operateur','lecture')" in sql,
 'sessions hashées':'token_hash CHAR(64)' in sql,
 'expiration et révocation':'expire_le DATETIME' in sql and 'revoquee_le DATETIME' in sql,
 'journal audit':'CREATE TABLE IF NOT EXISTS journal_audit' in sql,
 'audit des commandes':"'commande_actionneur'" in sql,
 'pas de compte par défaut':'Aucun compte par défaut' in sql,
 'contrôle serveur documenté':'à chaque action sensible' in doc,
 'limite explicitée':"n'active pas encore" in doc,
}
for k,v in checks.items(): print(('OK' if v else 'FAIL')+' - '+k)
if not all(checks.values()): raise SystemExit(1)
print(f'{sum(checks.values())}/{len(checks)} contrôles V11 réussis.')
