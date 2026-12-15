#pragma once

#include <string>

// Renders one PDF page to a PNG. Archicad has no call that creates a
// drawing linked to an external PDF, so the page is placed as a figure.
struct PdfPageRaster
{
    bool          ok = false;
    unsigned      pageCount = 0;
    double        widthMetres = 0.0;
    double        heightMetres = 0.0;
    std::wstring  error;
};

// pageIndex is zero-based. pageCount is filled even when the page cannot be drawn.
// drawPage writes the PNG. Pass false to learn the page count without drawing.
PdfPageRaster RasterisePdfPage (const std::wstring& pdfPath, unsigned pageIndex, const std::wstring& pngPath, bool drawPage);
