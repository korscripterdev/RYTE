#pragma once

#include "reverse/BinaryFile.h"
#include "reverse/Disassembler.h"
#include "reverse/FunctionScanner.h"

#include <QList>
#include <QStringList>
#include <atomic>

// Compares two builds of a program function by function, like BinDiff: which functions are the
// same, which changed and how much, and which exist on one side only. Pure logic, safe on a
// worker thread.
namespace BinaryDiff {

struct Side {
	Disasm::Arch arch = Disasm::Arch::X86_64;
	BinaryFile::Info info;
	QByteArray data;
	QList<FunctionScanner::Function> functions;
};

struct Pair {
	enum Status { Identical, Changed, OnlyA, OnlyB };
	enum How { None, Name, Body, Calls };
	quint64 a = 0;
	quint64 b = 0;
	QString nameA;
	QString nameB;
	Status status = OnlyA;
	How how = None;
	double similarity = 0; // 0..1, the share of instructions both have
};

// A function's instructions as text, with the addresses that move between builds left out, so two
// builds of the same code read the same.
// nameOf, when given, names branch and call targets ("bl parse_args").
QStringList body(Disasm::Arch arch, const BinaryFile::Info &info, const QByteArray &data, quint64 address,
	const std::function<QString(quint64)> &nameOf = {});
double similarity(const QStringList &a, const QStringList &b);
// Every function of both sides, matched by name, then by identical body, then by the calls of matched pairs.
QList<Pair> compare(const Side &a, const Side &b, const std::atomic_bool *cancel = nullptr);

} // namespace BinaryDiff
