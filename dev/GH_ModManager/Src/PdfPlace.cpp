#include "GHModManagerPrecompiledHeader.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#pragma warning(push, 0)
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Graphics.Imaging.h>
#pragma warning(pop)

#include "PdfPlace.hpp"

#include <thread>
#include <vector>
#include <exception>

#pragma comment(lib, "windowsapp.lib")

namespace
{
constexpr unsigned kMaxPdfBytes = 64u * 1024u * 1024u;

std::wstring PdfErrorText (const winrt::hresult_error& err)
{
    std::wstring msg (err.message ().c_str ());
    if (msg.size () > 160)
        msg.resize (160);
    if (msg.empty ())
        msg = L"Could not read that PDF.";
    return msg;
}

std::vector<unsigned char> ReadPdfBytes (const std::wstring& path, std::wstring& error)
{
    HANDLE file = ::CreateFileW (path.c_str (), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = L"Could not open that PDF.";
        return {};
    }
    LARGE_INTEGER size {};
    if (!::GetFileSizeEx (file, &size) || size.QuadPart <= 0) {
        ::CloseHandle (file);
        error = L"That PDF is empty.";
        return {};
    }
    if ((unsigned long long) size.QuadPart > kMaxPdfBytes) {
        ::CloseHandle (file);
        error = L"That PDF is over 64 MB, so it was left alone.";
        return {};
    }
    std::vector<unsigned char> bytes ((size_t) size.QuadPart);
    DWORD got = 0;
    BOOL ok = ::ReadFile (file, bytes.data (), (DWORD) bytes.size (), &got, nullptr);
    ::CloseHandle (file);
    if (!ok || got != bytes.size ()) {
        error = L"Could not read that PDF.";
        return {};
    }
    return bytes;
}

template <typename Fn>
std::wstring OnPdfThread (Fn&& fn)
{
    std::wstring error;
    std::thread worker ([&] () {
        bool inited = false;
        try {
            winrt::init_apartment (winrt::apartment_type::multi_threaded);
            inited = true;
        } catch (const winrt::hresult_error&) {
        }
        try {
            fn (error);
        } catch (const winrt::hresult_error& err) {
            if (error.empty ())
                error = PdfErrorText (err);
        } catch (...) {
            if (error.empty ())
                error = L"Could not read that PDF.";
        }
        if (inited)
            winrt::uninit_apartment ();
    });
    worker.join ();
    return error;
}
}

PdfPageRaster RasterisePdfPage (const std::wstring& pdfPath, unsigned pageIndex, const std::wstring& pngPath, bool drawPage)
{
    PdfPageRaster result;
    std::vector<unsigned char> fileBytes;
    std::wstring readError;
    fileBytes = ReadPdfBytes (pdfPath, readError);
    if (fileBytes.empty ()) {
        result.error = readError.empty () ? L"Could not read that PDF." : readError;
        return result;
    }

    std::wstring threadError = OnPdfThread ([&] (std::wstring& error) {
        using namespace winrt::Windows::Storage::Streams;
        using namespace winrt::Windows::Data::Pdf;
        using namespace winrt::Windows::Graphics::Imaging;

        InMemoryRandomAccessStream input;
        {
            DataWriter writer (input);
            writer.WriteBytes (fileBytes);
            writer.StoreAsync ().get ();
            writer.DetachStream ();
        }
        input.Seek (0);
        PdfDocument doc = PdfDocument::LoadFromStreamAsync (input).get ();
        result.pageCount = doc.PageCount ();
        if (result.pageCount == 0) {
            error = L"That PDF has no pages.";
            return;
        }
        if (!drawPage) {
            result.ok = true;
            return;
        }
        if (pageIndex >= result.pageCount) {
            error = L"That page is not in the PDF.";
            return;
        }

        PdfPage page = doc.GetPage (pageIndex);
        winrt::Windows::Foundation::Size pageSize = page.Size ();
        result.widthMetres = (double) pageSize.Width / 96.0 * 0.0254;
        result.heightMetres = (double) pageSize.Height / 96.0 * 0.0254;
        if (result.widthMetres <= 0.0 || result.heightMetres <= 0.0) {
            error = L"That page has no paper size.";
            return;
        }

        const double dpi = 144.0;
        unsigned pxW = (unsigned) (pageSize.Width * dpi / 96.0);
        unsigned pxH = (unsigned) (pageSize.Height * dpi / 96.0);
        if (pxW < 1) pxW = 1;
        if (pxH < 1) pxH = 1;
        if (pxW > 8000) {
            pxH = pxH * 8000 / pxW;
            pxW = 8000;
        }
        if (pxH > 8000) {
            pxW = pxW * 8000 / pxH;
            pxH = 8000;
        }

        PdfPageRenderOptions options;
        options.DestinationWidth (pxW);
        options.DestinationHeight (pxH);
        options.BitmapEncoderId (BitmapEncoder::PngEncoderId ());

        InMemoryRandomAccessStream output;
        page.RenderToStreamAsync (output, options).get ();
        uint32_t pngBytes = (uint32_t) output.Size ();
        if (pngBytes == 0) {
            error = L"That page did not draw.";
            return;
        }
        output.Seek (0);
        DataReader reader (output);
        reader.LoadAsync (pngBytes).get ();
        std::vector<unsigned char> png (reader.UnconsumedBufferLength ());
        if (!png.empty ())
            reader.ReadBytes (png);
        reader.DetachStream ();

        HANDLE out = ::CreateFileW (pngPath.c_str (), GENERIC_WRITE, 0, nullptr,
                                    CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
        if (out == INVALID_HANDLE_VALUE) {
            error = L"Could not write the page picture.";
            return;
        }
        DWORD wrote = 0;
        BOOL ok = ::WriteFile (out, png.data (), (DWORD) png.size (), &wrote, nullptr);
        ::CloseHandle (out);
        if (!ok || wrote != png.size ()) {
            error = L"Could not write the page picture.";
            return;
        }
        result.ok = true;
    });

    if (!result.ok && result.error.empty ())
        result.error = threadError.empty () ? L"Could not read that PDF." : threadError;
    return result;
}
