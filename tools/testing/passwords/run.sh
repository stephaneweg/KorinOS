#!/bin/sh
# run.sh -- le banc de Mots de passe, sur un PC ; run.sh [DOSSIER]. Il faut OpenSSL 3.2 ou plus (Argon2) : celui du
# système, ou un autre par OSSL=DOSSIER (qui contient include/ et libcrypto.a).
set -e
R=$(cd "$(dirname "$0")/../../.." && pwd); D=${1:-$(mktemp -d)}
g++ -std=gnu++20 -Wall -Wextra -g -fsanitize=address,undefined ${OSSL:+-I"$OSSL/include"} "$R"/src/apps/passwords/vault.cpp "$R"/src/apps/passwords/generate.cpp \
	"$R/tools/testing/passwords/test.cpp" ${OSSL:+-L"$OSSL"} -lcrypto -ldl -lpthread -o "$D/pwtest"
"$D/pwtest" "$D"
