# Crest

Crest is a C99 HTTP service for parsing, inspecting, and converting binary data formats. It exposes a REST API for decoding, encoding, transcoding, structural inspection, and schema validation of MessagePack, CBOR, and a custom TLV format.

## Format support

| Format     | Decode | Encode | Inspect | Convert |
|------------|--------|--------|---------|---------|
| MessagePack | yes   | yes    | yes     | yes     |
| CBOR (RFC 7049) | yes | yes | yes   | yes     |
| Custom TLV | yes    | yes    | yes     | yes     |

## Building

Requires gcc and make. No external dependencies.

```sh
make
./crest
```

The server listens on port **4005**.

### Docker

```sh
docker compose up --build
```

## API

### `POST /decode/{format}`

Decode a binary payload to JSON. `{format}` is `msgpack`, `cbor`, or `tlv`.

**Request:** `Content-Type: application/octet-stream`, binary body.

**Response:** `200 OK`, `Content-Type: application/json`.

```sh
curl -X POST http://localhost:4005/decode/msgpack \
     -H "Content-Type: application/octet-stream" \
     --data-binary @payload.msgpack
```

---

### `POST /encode/{format}`

Encode a JSON payload to a binary format.

**Request:** `Content-Type: application/json`, JSON body.

**Response:** `200 OK`, `Content-Type: application/octet-stream`.

```sh
curl -X POST http://localhost:4005/encode/cbor \
     -H "Content-Type: application/json" \
     -d '{"sensor":"temp","value":23.4,"ts":1718000000}'
```

---

### `POST /convert/{from}/{to}`

Transcode directly between binary formats.

**Request:** Binary body in the source format.

**Response:** Binary body in the target format.

```sh
curl -X POST http://localhost:4005/convert/msgpack/cbor \
     -H "Content-Type: application/octet-stream" \
     --data-binary @input.msgpack \
     -o output.cbor
```

---

### `POST /inspect/{format}`

Return an annotated byte-level breakdown of the input.

**Response:** JSON array of annotation records:

```json
[
  {"offset": 0, "end": 1, "type": "fixmap",  "value": {"count": 2}},
  {"offset": 1, "end": 5, "type": "fixstr",  "value": {"length": 3}},
  ...
]
```

```sh
curl -X POST http://localhost:4005/inspect/tlv \
     -H "Content-Type: application/octet-stream" \
     --data-binary @record.tlv
```

---

### `POST /validate`

Validate decoded data against a JSON Schema-like schema.

**Request:** JSON object with `schema` and `data` fields.

**Response:**

```json
{"valid": true, "errors": []}
```

Supported schema keywords: `type`, `required`, `properties`, `items`,
`minLength`, `maxLength`, `minimum`, `maximum`, `enum`.

```sh
curl -X POST http://localhost:4005/validate \
     -H "Content-Type: application/json" \
     -d '{
       "schema": {
         "type": "object",
         "required": ["name", "age"],
         "properties": {
           "name": {"type": "string", "minLength": 1},
           "age":  {"type": "integer", "minimum": 0, "maximum": 150}
         }
       },
       "data": {"name": "alice", "age": 30}
     }'
```

---

### `GET /health`

Returns service status.

```sh
curl http://localhost:4005/health
# {"status":"ok","service":"crest","version":"1.0.0"}
```

---

## TLV format specification

Crest uses a fixed 8-byte header per field:

```
[4-byte type tag, big-endian][4-byte length, big-endian][N bytes value]
```

### Well-known type tags

| Tag    | Name     | Value encoding          |
|--------|----------|-------------------------|
| 0x0001 | string   | UTF-8 bytes             |
| 0x0002 | int32    | signed 32-bit big-endian |
| 0x0003 | int64    | signed 64-bit big-endian |
| 0x0004 | float64  | IEEE 754 double big-endian |
| 0x0005 | bool     | 1 byte: 0x00=false, 0x01=true |
| 0x0006 | bytes    | raw byte sequence       |
| 0x1001 | sequence | nested TLV items (container) |
| 0x1002 | record   | key-value pairs, keys encoded as string TLV (container) |

Tags in the range `0x1000–0x1FFF` are containers whose value is itself a TLV sequence.

---

## Source layout

```
src/
  main.c        HTTP server, routing
  http.c/h      Request parser, response helpers
  handler.c/h   Route handlers
  msgpack.c/h   MessagePack decoder/encoder (native mp_value_t)
  cbor.c/h      CBOR RFC 7049 decoder/encoder
  tlv.c/h       Custom TLV decoder/encoder
  convert.c/h   JSON serializer and recursive-descent parser
  schema.c/h    JSON Schema subset validation
  inspect.c/h   Byte-level annotator for all three formats
  stream.c/h    Bounded stream reader
  util.c/h      Endian helpers, hex, varints, string utilities
  value.c/h     Shared tagged-union value tree (Value)
  mp_bridge.c/h MessagePack encoder for shared Value type
```

## Error responses

All errors return a JSON object:

```json
{"error": "...", "status": 422}
```

HTTP status codes used: 200, 400, 404, 405, 422, 500.
