from pathlib import Path

root = Path(__file__).resolve().parents[1]
data = (root / "web_api.h").read_bytes()
assert data.count(b"\r\n") == data.count(b"\n"), "web_api.h must retain CRLF"
source = data.decode("utf-8")
start = source.index("static void httpBatteryCaptureCsv(){")
end = source.index("// GET /api/network/events", start)
handler = source[start:end]
assert "responseChunk.reserve(4096)" in handler
assert "responseChunk+=row" in handler
assert "if(responseChunk.length()>=4096)" in handler
assert "server.sendContent(row+" not in handler, "must not send one network chunk per CSV row"
assert "#define BATTERY_CSV_ADD" in handler and "#undef BATTERY_CSV_ADD" in handler
assert "if(condition)row+=(value)" in handler, "empty columns should avoid formatting allocations"
assert "if(responseChunk.length())server.sendContent(responseChunk)" in handler
assert 'server.sendContent("",0)' in handler, "must terminate chunked response"
print("PASS: battery CSV exporter coalesces output, avoids empty-field allocations, and preserves web_api.h CRLF")
