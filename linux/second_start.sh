#!/bin/bash
# In Ubuntu: a second start of Artery with the same settings hands its address over and ends; with others it is a window of its own.
app=~/artery/Artery; t=$(mktemp -d); mine=(); fails=0
trap 'kill "${mine[@]}" 2> /dev/null; rm -rf $t' EXIT
say() { if [ "$1" = "$2" ]; then echo "PASS $3"; else echo "FAIL $3 ($1, not $2)"; fails=$((fails + 1)); fi; }
mkdir $t/a $t/b; echo '{"keep_tabs": true}' > $t/a/settings.json; echo '{}' > $t/b/settings.json
start() { ARTERY_SETTINGS=$t/$1/settings.json $app "$2" > /dev/null 2>&1 & mine+=($!); }
start a 'data:text/html,<title>one</title>'; first=$!; sleep 4
start a 'data:text/html,<title>two</title>'; second=$!; sleep 3
say "$(kill -0 $first 2> /dev/null && echo runs)" runs 'the first window stays'
say "$(kill -0 $second 2> /dev/null && echo runs)" '' 'the second start ended'
wait $second; say $? 0 'without an error'
say "$(grep -o '<title>[a-z]*' $t/a/tabs.json | tr '\n' ' ')" '<title>one <title>two ' 'its address is a tab of the first'
start b 'data:text/html,<title>three</title>'; third=$!; sleep 3
say "$(kill -0 $third 2> /dev/null && echo runs)" runs 'with other settings it is a window of its own'
echo "$fails failed"; exit $fails
