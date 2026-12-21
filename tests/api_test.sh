#!/bin/bash
# HTTP-level tests: starts ticketd on a throwaway DB and checks the API with curl.
# Run from the project root: make apitest
cd "$(dirname "$0")/.." || exit 1
DB=/tmp/ticketd_api_test.db; LOG=/tmp/ticketd_api_test.log; OUT=/tmp/ticketd_api_body
PORT=8099; B=http://127.0.0.1:$PORT
CJAR=/tmp/ticketd_cust.jar; AJAR=/tmp/ticketd_admin.jar
rm -f "$DB" "$CJAR" "$AJAR"
TICKETD_DB=$DB PORT=$PORT ./ticketd >"$LOG" 2>&1 &
PID=$!
trap 'kill $PID 2>/dev/null' EXIT
for _ in $(seq 50); do curl -s "$B/api/shows" >/dev/null && break; sleep 0.1; done
ADMIN_PW=$(grep -o 'password: .*' "$LOG" | cut -d' ' -f2)

pass=0; fail=0; BODY=""
ok()  { pass=$((pass+1)); }
bad() { fail=$((fail+1)); echo "  FAIL: $1 (got $2, body: ${BODY:0:150})"; }
# t NAME WANT_STATUS METHOD PATH [COOKIEJAR] [JSON]
t() {
  local args=(-s -o "$OUT" -w '%{http_code}' -X "$3" "$B$4")
  [ -n "$5" ] && args+=(-b "$5" -c "$5")
  [ -n "$6" ] && args+=(-H 'Content-Type: application/json' --data "$6")
  local got; got=$(curl "${args[@]}"); BODY=$(cat "$OUT")
  if [ "$got" = "$2" ]; then ok; else bad "$1" "$got"; fi
}
has()  { if echo "$BODY" | grep -q -- "$2"; then ok; else bad "$1: body lacks $2" "-"; fi; }
hasnt(){ if echo "$BODY" | grep -q -- "$2"; then bad "$1: body has $2" "-"; else ok; fi; }
id_of() { echo "$BODY" | grep -o '"id":[0-9]*' | head -1 | cut -d: -f2; }

echo "public browsing"
t "list shows" 200 GET /api/shows; has "list" "Lantern"; has "bengali" "নমুনা"
n=$(echo "$BODY" | grep -o '"title_bn"' | wc -l); [ "$n" = 7 ] && ok || bad "7 visible shows" "$n"
hasnt "hidden show not listed" "Folk Music"
t "filter events" 200 GET "/api/shows?kind=event"; hasnt "no plays in events" '"kind":"play"'
t "bad kind" 400 GET "/api/shows?kind=zzz"
t "show detail" 200 GET /api/shows/1; has "description" "SAMPLE DATA"
t "missing show" 404 GET /api/shows/999
t "hidden show detail" 404 GET /api/shows/8
curl -s -i "$B/api/shows" | grep -qi 'charset=utf-8' && ok || bad "utf-8 content type" "-"
t "path traversal" 404 GET /../sql/schema.sql
code=$(curl -s --path-as-is -o /dev/null -w '%{http_code}' "$B/../sql/schema.sql"); [ "$code" = 404 ] && ok || bad "traversal raw" "$code"

echo "anonymous and customer cannot reach protected routes"
t "anon me" 200 GET /api/auth/me; has "me null" '"data":null'
t "anon book" 401 POST /api/bookings "" '{"show_id":1,"quantity":1}'
t "anon admin stats" 401 GET /api/admin/stats
t "anon unknown admin path" 401 GET /api/admin/nothing
t "bad otp" 401 POST /api/auth/otp/verify "" '{"phone":"9876543210","otp":"000000"}'
t "bad phone" 400 POST /api/auth/otp/request "" '{"phone":"12345"}'
t "otp request" 200 POST /api/auth/otp/request "" '{"phone":"9876543210"}'
grep -q "code for 9876543210" "$LOG" && ok || bad "otp printed to console" "-"
t "customer login" 200 POST /api/auth/otp/verify $CJAR '{"phone":"9876543210","otp":"123456"}'; has "role" '"role":"customer"'
t "admin phone via customer otp" 403 POST /api/auth/otp/verify "" '{"phone":"9000000000","otp":"123456"}'
for r in "GET /api/admin/stats" "GET /api/admin/bookings" "GET /api/admin/shows" "GET /api/admin/venues" \
         "POST /api/admin/shows" "PUT /api/admin/shows/1" "POST /api/admin/venues" "PUT /api/admin/venues/1" \
         "POST /api/admin/bookings/1/mark-paid" "POST /api/admin/bookings/1/mark-refunded" \
         "POST /api/admin/bookings/1/cancel" "GET /api/admin/nothing"; do
  set -- $r; t "customer blocked: $r" 403 "$1" "$2" $CJAR '{}'
done

echo "customer booking flow"
t "invalid email" 400 POST /api/bookings $CJAR '{"show_id":1,"quantity":1,"name":"A","email":"nope"}'
t "quantity 11" 400 POST /api/bookings $CJAR '{"show_id":1,"quantity":11,"name":"A","email":"a@b.co"}'
t "quantity 0" 400 POST /api/bookings $CJAR '{"show_id":1,"quantity":0,"name":"A","email":"a@b.co"}'
t "quantity as string" 400 POST /api/bookings $CJAR '{"show_id":1,"quantity":"2","name":"A","email":"a@b.co"}'
code=$(curl -s -o /dev/null -w '%{http_code}' -b $CJAR -H 'Content-Type: text/plain' --data '{"show_id":1}' "$B/api/bookings"); [ "$code" = 415 ] && ok || bad "415 on text/plain" "$code"
t "external show" 409 POST /api/bookings $CJAR '{"show_id":4,"quantity":1,"name":"A","email":"a@b.co"}'
t "no-booking show" 409 POST /api/bookings $CJAR '{"show_id":6,"quantity":1,"name":"A","email":"a@b.co"}'
t "hidden show" 409 POST /api/bookings $CJAR '{"show_id":8,"quantity":1,"name":"A","email":"a@b.co"}'
t "missing show" 404 POST /api/bookings $CJAR '{"show_id":999,"quantity":1,"name":"A","email":"a@b.co"}'
t "book 2 seats" 201 POST /api/bookings $CJAR '{"show_id":1,"quantity":2,"name":"Asha Roy","email":"asha@example.com"}'
has "reference" '"reference":"TK-'; has "total" '"total_paise":60000'; B1=$(id_of)
t "seats left 118" 200 GET /api/shows/1; has "118 left" '"seats_left":118'
t "last 2 seats: ask 3" 409 POST /api/bookings $CJAR '{"show_id":7,"quantity":3,"name":"A","email":"a@b.co"}'
t "last 2 seats: ask 2" 201 POST /api/bookings $CJAR '{"show_id":7,"quantity":2,"name":"A","email":"a@b.co"}'; B7=$(id_of)
t "sold out" 409 POST /api/bookings $CJAR '{"show_id":7,"quantity":1,"name":"A","email":"a@b.co"}'
t "sold out show detail" 200 GET /api/shows/7; has "bookable false" '"bookable":0'
t "my bookings" 200 GET /api/me/bookings $CJAR; has "mine" "Asha Roy"
t "cancel own" 200 POST /api/me/bookings/$B1/cancel $CJAR; has "cancelled" '"booking_status":"cancelled"'
t "seats returned" 200 GET /api/shows/1; has "120 left" '"seats_left":120'
t "cancel twice" 409 POST /api/me/bookings/$B1/cancel $CJAR
t "cancel missing" 404 POST /api/me/bookings/9999/cancel $CJAR

echo "admin flow"
t "admin wrong pw" 401 POST /api/auth/admin/login "" '{"phone":"9000000000","password":"wrong","otp":"123456"}'
t "admin wrong otp" 401 POST /api/auth/admin/login "" "{\"phone\":\"9000000000\",\"password\":\"$ADMIN_PW\",\"otp\":\"111111\"}"
t "admin login" 200 POST /api/auth/admin/login $AJAR "{\"phone\":\"9000000000\",\"password\":\"$ADMIN_PW\",\"otp\":\"123456\"}"; has "admin role" '"role":"admin"'
curl -s -i -X POST -H 'Content-Type: application/json' --data "{\"phone\":\"9000000000\",\"password\":\"$ADMIN_PW\",\"otp\":\"123456\"}" "$B/api/auth/admin/login" | grep -i '^set-cookie' | grep -qi 'httponly' && ok || bad "HttpOnly cookie" "-"
t "admin cannot use customer booking" 403 POST /api/bookings $AJAR '{"show_id":1,"quantity":1,"name":"A","email":"a@b.co"}'
t "stats" 200 GET /api/admin/stats $AJAR; has "stats" '"paid_revenue_paise":0'; has "stats unpaid" '"unpaid_bookings":1'
t "bookings list" 200 GET /api/admin/bookings $AJAR; has "list" '"total":2'
t "search by phone" 200 GET "/api/admin/bookings?q=9876543210" $AJAR; has "found" "Asha Roy"
t "search miss" 200 GET "/api/admin/bookings?q=zzzz" $AJAR; has "none" '"total":0'
t "filter cancelled" 200 GET "/api/admin/bookings?booking_status=cancelled" $AJAR; has "one" '"total":1'
t "bad filter" 400 GET "/api/admin/bookings?payment_status=x" $AJAR
t "mark paid" 200 POST /api/admin/bookings/$B7/mark-paid $AJAR; has "paid" '"payment_status":"paid"'
t "mark paid twice" 409 POST /api/admin/bookings/$B7/mark-paid $AJAR
t "revenue" 200 GET /api/admin/stats $AJAR; has "revenue" '"paid_revenue_paise":30000'
t "customer cannot cancel paid" 409 POST /api/me/bookings/$B7/cancel $CJAR
t "refund" 200 POST /api/admin/bookings/$B7/mark-refunded $AJAR
t "admin cancel returns seats" 200 POST /api/admin/bookings/$B7/cancel $AJAR
t "show 7 seats back" 200 GET /api/shows/7; has "2 left" '"seats_left":2'
t "missing booking" 404 POST /api/admin/bookings/9999/mark-paid $AJAR
NEW='{"title":"Test Show","title_bn":"পরীক্ষা","kind":"play","venue_id":1,"starts_at":"2099-01-01T18:00","duration_minutes":90,"price_paise":10000,"capacity":5,"description":"d","status":"published","booking_mode":"native"}'
t "create show" 201 POST /api/admin/shows $AJAR "$NEW"; SID=$(id_of)
t "bad date" 400 POST /api/admin/shows $AJAR "${NEW/2099-01-01/2099-02-31}"
t "external needs url" 400 POST /api/admin/shows $AJAR "${NEW/native/external}"
t "bad venue" 400 POST /api/admin/shows $AJAR "${NEW/\"venue_id\":1/\"venue_id\":99}"
t "zero capacity" 400 POST /api/admin/shows $AJAR "${NEW/\"capacity\":5/\"capacity\":0}"
t "book new show" 201 POST /api/bookings $CJAR "{\"show_id\":$SID,\"quantity\":3,\"name\":\"A\",\"email\":\"a@b.co\"}"
t "capacity below sold" 409 PUT /api/admin/shows/$SID $AJAR "${NEW/\"capacity\":5/\"capacity\":2}"
t "capacity to sold" 200 PUT /api/admin/shows/$SID $AJAR "${NEW/\"capacity\":5/\"capacity\":3}"
t "hide show" 200 PUT /api/admin/shows/$SID $AJAR "${NEW/published/hidden}"
t "hidden not public" 404 GET /api/shows/$SID
t "update missing" 404 PUT /api/admin/shows/9999 $AJAR "$NEW"
t "venue create" 201 POST /api/admin/venues $AJAR '{"name":"New Hall","address":"Somewhere"}'; VID=$(id_of)
t "venue update" 200 PUT /api/admin/venues/$VID $AJAR '{"name":"Renamed Hall","address":"Elsewhere"}'; has "renamed" "Renamed Hall"
t "venue invalid" 400 POST /api/admin/venues $AJAR '{"name":"","address":"x"}'
t "logout" 200 POST /api/auth/logout $AJAR
t "after logout" 401 GET /api/admin/stats $AJAR

echo "limits"
big=$(head -c 20000 /dev/zero | tr '\0' 'a')
code=$(curl -s -o /dev/null -w '%{http_code}' -H 'Content-Type: application/json' --data "{\"x\":\"$big\"}" "$B/api/auth/otp/request"); [ "$code" = 413 ] && ok || bad "413 oversize body" "$code"
t "malformed json" 400 POST /api/auth/otp/request "" '{"phone":'
t "nested json rejected" 400 POST /api/auth/otp/request "" '{"phone":{"a":1}}'
for i in 1 2 3 4 5; do curl -s -o /dev/null -H 'Content-Type: application/json' --data '{"phone":"9000000000","password":"x","otp":"123456"}' "$B/api/auth/admin/login"; done
t "admin lockout" 429 POST /api/auth/admin/login "" "{\"phone\":\"9000000000\",\"password\":\"$ADMIN_PW\",\"otp\":\"123456\"}"

echo; echo "$pass passed, $fail failed"
[ "$fail" = 0 ]
