# All tests of an engine without a window, side by side. usage: bash test/engine.sh [path/to/blood-browser.exe]
cd "$(dirname "$0")/.."; exe=${1:-engine/out/blood-browser.exe}; mkdir -p .work/after
node=$(command -v node || echo "$LOCALAPPDATA/Programs/Microsoft VS Code/Code.exe")
tests="serve rest leave names hang tls wheel idle typed cache profile download_big hole drawing adverts"
for t in $tests; do
  (NODE_NO_WARNINGS=1 ELECTRON_RUN_AS_NODE=1 timeout 100 "$node" test/$t.mjs "$exe" > .work/after/$t.txt 2>&1; echo "exit $?" >> .work/after/$t.txt) &
done
wait
for t in $tests; do echo "$t: $(tail -1 .work/after/$t.txt), $(grep -c '^ *\(ok\|PASS\)' .work/after/$t.txt) passed$(grep -m3 '^ *FAIL' .work/after/$t.txt | sed 's/^/\n  /')"; done
