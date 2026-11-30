#pragma once

#include <QByteArray>

// Messages on a language-server (LSP) or debug-adapter (DAP) stream: "Content-Length: N\r\n\r\n" and N
// bytes of JSON. Shared by LspClient and DapClient.
namespace ContentLength {

QByteArray frame(const QByteArray &body);

// Takes the first whole message off the front of `buffer` into *body. False while the message is still
// arriving. A header without a usable Content-Length is dropped, so one bad message can't stall the stream.
bool take(QByteArray &buffer, QByteArray *body);

}
