#!/bin/sh
# Makes the certificates of tls.mjs, good for 30 years. The keys of both authorities are thrown away.
# usage: sh make.sh   (in this folder, with OpenSSL)
export MSYS_NO_PATHCONV=1
printf '%s\n' '[req]' 'distinguished_name=dn' '[dn]' '[ca]' 'basicConstraints=critical,CA:TRUE' 'keyUsage=critical,keyCertSign,cRLSign' \
  '[good]' 'basicConstraints=critical,CA:FALSE' 'extendedKeyUsage=serverAuth' 'subjectAltName=DNS:localhost,IP:127.0.0.1' \
  '[name]' 'basicConstraints=critical,CA:FALSE' 'extendedKeyUsage=serverAuth' 'subjectAltName=DNS:other.example' > tmp.cnf
key='-newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes'
for ca in ca stranger; do openssl req -x509 -new $key -keyout tmp-$ca.key -out $ca.pem -subj "/CN=Artery test $ca" -days 10950 -config tmp.cnf -extensions ca; done
leaf() { # name authority extensions
  openssl req -new $key -keyout $1.key -out tmp.csr -subj "/CN=Artery test $1" -config tmp.cnf
  openssl x509 -req -sha256 -in tmp.csr -CA $2.pem -CAkey tmp-$2.key -set_serial 0x$(openssl rand -hex 8) -out $1.pem -days 10950 -extfile tmp.cnf -extensions $3
}
leaf good ca good; leaf name ca name; leaf unknown stranger good
rm -f tmp.cnf tmp.csr tmp-*.key stranger.pem
