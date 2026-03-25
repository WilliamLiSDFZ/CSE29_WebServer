#!/usr/bin/env bash
set -euo pipefail

BASE_URL="http://localhost:8081"
TOTAL_REQUESTS=1200

POST_RATIO=70
REACT_RATIO=20
CHATS_RATIO=10

request_count=0
post_count=0
react_count=0
chats_count=0

latest_chat_id=0

progress() {
    echo "[progress] total=$request_count posts=$post_count reacts=$react_count chats=$chats_count"
}

fail() {
    echo "[error] $1"
    exit 1
}

curl_check() {
    local url="$1"
    local desc="$2"

    http_code=$(curl -sS -o /tmp/chat_resp.txt -w "%{http_code}" "$url") \
        || fail "curl failed: $desc"

    if [[ "$http_code" -lt 200 || "$http_code" -ge 300 ]]; then
        echo "[error] HTTP $http_code for $desc"
        cat /tmp/chat_resp.txt
        exit 1
    fi
}

echo "[start] testing server at $BASE_URL"

for ((i=1;i<=TOTAL_REQUESTS;i++)); do

    r=$((RANDOM % 100))

    # ---- POST ----
    if (( r < POST_RATIO )); then
        user="user$((RANDOM % 50))"
        msg="hello_$i"

        url="${BASE_URL}/post?user=${user}&message=${msg}"
        curl_check "$url" "POST"

        latest_chat_id=$((latest_chat_id + 1))

        ((post_count++))
        ((request_count++))

    # ---- REACT ----
    elif (( r < POST_RATIO + REACT_RATIO )) && (( latest_chat_id > 0 )); then

        user="reactor$((RANDOM % 20))"
        reaction="like$((RANDOM % 10))"

        id=$(( (RANDOM % latest_chat_id) + 1 ))

        url="${BASE_URL}/react?user=${user}&message=${reaction}&id=${id}"
        curl_check "$url" "REACT"

        ((react_count++))
        ((request_count++))

    # ---- CHATS ----
    else
        url="${BASE_URL}/chats"
        curl_check "$url" "CHATS"

        ((chats_count++))
        ((request_count++))
    fi

    if (( i % 50 == 0 )); then
        progress
    fi
done

echo "[done] test finished"
progress