// SPDX-License-Identifier: MIT
// makexbf.cpp: the toolkit turns its own description of its looks into the form it reads fast (N-927t). The open core has a tool of its own for that (GenXbfDLL), which needs a
// second build of half the core; the same steps work inside the finished library.
#include "precomp.h"
#include <corep.h>
#include <DXamlCore.h>
#include <ParserAPI.h>
#include <XamlParserIncludes.h>
#include <ObjectWriterNodeList.h>
#include <ObjectWriter.h>
#include <ObjectWriterSettings.h>
#include <XbfVersioning.h>
#include <XbfWriter.h>
#include <ParserErrorService.h>

static HRESULT make(CCoreServices *core, const BYTE *text, UINT32 size, BYTE **out, UINT32 *made, UINT32 *line, UINT32 *column)
{
    auto context = std::static_pointer_cast<XamlSchemaContext>(core->GetSchemaContext()); xstring_ptr nobody;
    IFC_RETURN(context->PushSourceAssembly(nobody)); auto pop = wil::scope_exit([&] { context->PopSourceAssembly(); });
    auto errors = std::make_shared<ParserErrorService>(); errors->Initialize(core); IFC_RETURN(context->SetErrorService(errors));
    std::shared_ptr<XamlTextReader> reader; IFC_RETURN(XamlTextReader::Create(context, XamlTextReaderSettings(false, true, false), size, text, reader));
    std::shared_ptr<ObjectWriter> writer; ObjectWriterSettings how; how.set_EnableEncoding(true); IFC_RETURN(ObjectWriter::Create(context, how, writer));
    auto where = wil::scope_exit([&] { XamlLineInfo at = reader->CurrentNode().get_LineInfo(); *line = at.LineNumber(); *column = at.LinePosition(); });
    HRESULT hr; while ((hr = reader->Read()) == S_OK) IFC_RETURN(writer->WriteNode(reader->CurrentNode()));
    IFC_RETURN(hr);
    auto nodes = writer->GetNodeList(); if (nodes) IFC_RETURN(nodes->Optimize());
    std::array<byte, Parser::c_xbfHashSize> none = {}; auto binary = std::make_shared<XbfWriter>(core, Parser::Versioning::OSVersions::WIN10_19H1);
    return binary->GetOptimizedBinaryEncodingFromReader(reader, nodes, none, false, made, out);
}

extern "C" __declspec(dllexport) HRESULT WINAPI NisseMakeXbf(const BYTE *text, UINT32 size, BYTE **out, UINT32 *made, UINT32 *line, UINT32 *column)
{
    *out = nullptr; *made = *line = *column = 0; bool started = false;
    if (!DirectUI::DXamlCore::GetCurrent()) { IFC_RETURN(DirectUI::DXamlCore::Initialize(InitializationType::Xbf)); started = true; }
    CCoreServices *core = DirectUI::DXamlCore::GetCurrent()->GetHandle(); core->SetIsGeneratingBinaryXaml(true);
    HRESULT hr = make(core, text, size, out, made, line, column); core->SetIsGeneratingBinaryXaml(false);
    if (started) DirectUI::DXamlCore::Deinitialize();
    return hr;
}
