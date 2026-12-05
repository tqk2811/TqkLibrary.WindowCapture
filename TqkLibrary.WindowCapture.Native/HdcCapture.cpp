#include "HdcCapture.hpp"

HdcCapture* HdcCapture_Alloc()
{
	return new HdcCapture();
}
HdcCaptureMode HdcCapture_GetMode(HdcCapture* hdcCapture)
{
	if (!hdcCapture) return HdcCaptureMode_BitBlt;
	return hdcCapture->GetMode();
}
VOID HdcCapture_SetMode(HdcCapture* hdcCapture, HdcCaptureMode mode)
{
	if (hdcCapture) hdcCapture->SetMode(mode);
}





HdcCapture::HdcCapture()
{
	this->_hdc = CreateCompatibleDC(NULL);
	if (!this->_hdc)
		return;
}
HdcCapture::~HdcCapture()
{
	if (_hdc)
		DeleteDC(_hdc);
	_hdc = NULL;
	
	if (_hdcDest)
		DeleteDC(_hdcDest);
	_hdcDest = NULL;
	
	if (_pBitmapBuffer)
		delete[] _pBitmapBuffer;
	_pBitmapBuffer = nullptr;
	_bufferSize = 0;
}

HdcCaptureMode HdcCapture::GetMode()
{
	return this->_mode;
}
VOID HdcCapture::SetMode(HdcCaptureMode mode)
{
	_mode = mode;
}

BOOL HdcCapture::InitWindowCapture(HWND hwnd)
{
	if (!this->_hdc)
		return FALSE;

	if (!_renderToSurface.Init())
		return FALSE;

	if (!IsValidWindow(hwnd))
		return FALSE;

	// Reset cached resources on re-initialization
	if (_hdcDest)
	{
		DeleteDC(_hdcDest);
		_hdcDest = NULL;
	}
	
	// Note: Keep buffer allocated, it will resize if needed
	_lastWidth = 0;
	_lastHeight = 0;

	this->m_hwnd = hwnd;
	this->m_hmonitor = NULL;

	return TRUE;
}
BOOL HdcCapture::InitMonitorCapture(HMONITOR hmonitor)
{
	if (!this->_hdc)
		return FALSE;

	if (!this->IsValidMonitor(hmonitor))
		return FALSE;

	if (!this->_renderToSurface.Init())
		return FALSE;

	// Reset cached resources on re-initialization
	if (_hdcDest)
	{
		DeleteDC(_hdcDest);
		_hdcDest = NULL;
	}
	
	// Note: Keep buffer allocated, it will resize if needed
	_lastWidth = 0;
	_lastHeight = 0;

	this->m_hmonitor = hmonitor;
	this->m_hwnd = NULL;
	return TRUE;
}

BOOL HdcCapture::Render(IDXGISurface* surface, bool isNewSurface, bool& isNewtargetView)
{
	BOOL result = _renderToSurface.InitializeSurface(surface, isNewSurface, isNewtargetView);

	BITMAP bitmap{};
	HBITMAP hBitmap = CaptureToHBitmap(this->_mode);
	if (!hBitmap || hBitmap == INVALID_HANDLE_VALUE)
		return FALSE;

	// Do not select hBitmap into _hdc: GetDIBits requires the bitmap NOT be selected into a DC,
	// and DeleteObject fails on a selected bitmap (leaks one GDI object per frame).
	result = GetObject(hBitmap, sizeof(BITMAP), &bitmap) == sizeof(BITMAP);
	if (result)
	{
		ComPtr<ID3D11Device> device = _renderToSurface.GetDevive();
		ComPtr<ID3D11DeviceContext> deviceCtx = _renderToSurface.GetDeviceContext();

		result = CopyBitmapToTexture(hBitmap, this->_hdc, device.Get(), deviceCtx.Get(), _renderTexture);

		if (result)
			result = _renderToSurface.SendTexture(_renderTexture.Get());

		if (result)
			result = _renderToSurface.Render();
	}

	DeleteObject(hBitmap);

	return result;
}
BOOL HdcCapture::CaptureImage(void* data, UINT32 width, UINT32 height, UINT32 linesize)
{
	BOOL result = FALSE;
	HRESULT hr{};
	BITMAP bitmap{};
	BITMAPINFOHEADER bi{ };
	DWORD dwBmpSize = 0;


	HBITMAP hBitmap = CaptureToHBitmap(this->_mode);
	if (!hBitmap || hBitmap == INVALID_HANDLE_VALUE)
		return FALSE;

	// Do not select hBitmap into _hdc: GetDIBits requires the bitmap NOT be selected into a DC,
	// and DeleteObject fails on a selected bitmap (leaks one GDI object per frame).

	result = GetObject(hBitmap, sizeof(BITMAP), &bitmap) == sizeof(BITMAP);
	if (!result)
		goto end;


	bi.biSize = sizeof(BITMAPINFOHEADER);
	bi.biWidth = bitmap.bmWidth;
	bi.biHeight = -bitmap.bmHeight;
	bi.biPlanes = 1;
	bi.biBitCount = 32;
	bi.biCompression = BI_RGB;
	bi.biSizeImage = 0;
	bi.biXPelsPerMeter = 0;
	bi.biYPelsPerMeter = 0;
	bi.biClrUsed = 0;
	bi.biClrImportant = 0;

	dwBmpSize = bitmap.bmWidth * 4 * bitmap.bmHeight;

	if (width != bitmap.bmWidth || height != bitmap.bmHeight || dwBmpSize != height * linesize)
	{
		result = FALSE;
		goto end;
	}

	result = GetDIBits(this->_hdc, hBitmap, 0,
		(UINT)bitmap.bmHeight,
		data,
		(BITMAPINFO*)&bi,
		DIB_RGB_COLORS) == bitmap.bmHeight;
	if (!result)
		goto end;

end:
	DeleteObject(hBitmap);
	return result;
}

BOOL HdcCapture::GetSize(UINT32& width, UINT32& height)
{
	BOOL result = FALSE;
	HDC hdcSource{ 0 };

	hdcSource = GetDC(this->m_hwnd);
	if (!hdcSource)
		goto end;

#ifdef __CheckBitmap__
	HGDIOBJ srcHbitmap;
	srcHbitmap = GetCurrentObject(hdcSource, OBJ_BITMAP);

	BITMAP srcBitmapHeader;
	memset(&srcBitmapHeader, 0, sizeof(BITMAP));
	GetObject(srcHbitmap, sizeof(BITMAP), &srcBitmapHeader);

	width = srcBitmapHeader.bmWidth;
	height = srcBitmapHeader.bmHeight;
#else
	RECT rcClient;
	if (!GetClientRect(this->m_hwnd, &rcClient))
		goto end;

	width = rcClient.right - rcClient.left;
	height = rcClient.bottom - rcClient.top;
#endif
	result = TRUE;

end:
	if (hdcSource)
		ReleaseDC(this->m_hwnd, hdcSource);
	return result;
}



HBITMAP HdcCapture::CaptureToHBitmap(HdcCaptureMode mode)
{
	BOOL isSuccess = FALSE;
	int width;
	int height;
	int srcX = 0, srcY = 0;

	//release
	HDC hdcSource{ 0 };
	HDC hdcDest{ 0 };

	//return
	HBITMAP hBitmap{ 0 };
	HGDIOBJ oldBitmap = NULL;

	DPI_AWARENESS_CONTEXT oldContext = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	if (this->m_hmonitor)
	{
		MONITORINFO mi = { sizeof(MONITORINFO) };
		if (!GetMonitorInfo(this->m_hmonitor, &mi))
			goto end;
		srcX = mi.rcMonitor.left;
		srcY = mi.rcMonitor.top;
		width = mi.rcMonitor.right - mi.rcMonitor.left;
		height = mi.rcMonitor.bottom - mi.rcMonitor.top;

		hdcSource = GetDC(NULL);
	}
	else if (this->m_hwnd)
	{
		hdcSource = GetDC(this->m_hwnd);

#ifdef __CheckBitmap__
		HGDIOBJ srcHbitmap;
		srcHbitmap = GetCurrentObject(hdcSource, OBJ_BITMAP);

		BITMAP srcBitmapHeader;
		memset(&srcBitmapHeader, 0, sizeof(BITMAP));
		GetObject(srcHbitmap, sizeof(BITMAP), &srcBitmapHeader);

		width = srcBitmapHeader.bmWidth;
		height = srcBitmapHeader.bmHeight;
#else
		RECT rcClient;
		if (!GetClientRect(this->m_hwnd, &rcClient))
			goto end;

		width = rcClient.right - rcClient.left;
		height = rcClient.bottom - rcClient.top;
#endif
	}
	else goto end;

	if (!hdcSource)
		goto end;

	// Reuse cached DC or create new one
	if (!_hdcDest)
	{
		_hdcDest = CreateCompatibleDC(hdcSource);
		if (!_hdcDest)
			goto end;
	}
	hdcDest = _hdcDest;

	hBitmap = CreateCompatibleBitmap(hdcSource, width, height);
	if (!hBitmap)
		goto end;

	oldBitmap = SelectObject(hdcDest, hBitmap);

	//SetMapMode(hdcDest, MM_LOENGLISH);
	//SetStretchBltMode(hdcDest, COLORONCOLOR);

	switch (mode)
	{
	case HdcCaptureMode::HdcCaptureMode_BitBlt:
		if (!BitBlt(hdcDest, 0, 0, width, height, hdcSource, srcX, srcY, SRCCOPY))
			goto end;
		isSuccess = TRUE;
		break;

	case HdcCaptureMode::HdcCaptureMode_PrintWindow://PrintWindow only work with HWND
		if (this->m_hwnd)
		{
			// PrintWindow (without PW_CLIENTONLY) draws the WHOLE window (border + title bar) with the
			// window rect's top-left at (0,0). Drawing straight into the client-sized bitmap gave an image
			// shifted by the non-client area. PW_CLIENTONLY is not reliable together with
			// PW_RENDERFULLCONTENT, so render the full window into a temporary bitmap then copy only the
			// client area out of it, matching the client-area contract of BitBlt / GetSize.
			isSuccess = PrintWindowClientArea(hdcSource, hdcDest, width, height);
		}
		break;

	default:
		goto end;
	}

end:
	// Restore on every path (including BitBlt failure): a bitmap still selected into the cached
	// _hdcDest cannot be deleted by DeleteObject and leaks one GDI object per failed frame.
	if (oldBitmap) SelectObject(hdcDest, oldBitmap);
	SetThreadDpiAwarenessContext(oldContext);
	// Don't delete cached DC
	//if (hdcDest) DeleteDC(hdcDest);
	if (hdcSource) 
	{
		if (this->m_hmonitor)
			ReleaseDC(NULL, hdcSource);
		else if (this->m_hwnd)
			ReleaseDC(this->m_hwnd, hdcSource);
	}
	if (isSuccess) return hBitmap;
	if (hBitmap) DeleteObject(hBitmap);
	return NULL;
}

BOOL HdcCapture::PrintWindowClientArea(HDC hdcSource, HDC hdcDest, int width, int height)
{
	BOOL result = FALSE;
	RECT rcWindow{};
	POINT clientOrigin{ 0, 0 };
	int windowWidth = 0;
	int windowHeight = 0;

	//release
	HDC hdcWindow{ 0 };
	HBITMAP hWindowBitmap{ 0 };
	HGDIOBJ oldWindowBitmap = NULL;

	if (!GetWindowRect(this->m_hwnd, &rcWindow))
		goto end;
	if (!ClientToScreen(this->m_hwnd, &clientOrigin))
		goto end;

	windowWidth = rcWindow.right - rcWindow.left;
	windowHeight = rcWindow.bottom - rcWindow.top;
	if (windowWidth <= 0 || windowHeight <= 0)
		goto end;

	hdcWindow = CreateCompatibleDC(hdcSource);
	if (!hdcWindow)
		goto end;

	hWindowBitmap = CreateCompatibleBitmap(hdcSource, windowWidth, windowHeight);
	if (!hWindowBitmap)
		goto end;

	oldWindowBitmap = SelectObject(hdcWindow, hWindowBitmap);

	if (!PrintWindow(this->m_hwnd, hdcWindow, PW_RENDERFULLCONTENT))
		if (!PrintWindow(this->m_hwnd, hdcWindow, 0))
			goto end;

	result = BitBlt(hdcDest, 0, 0, width, height,
		hdcWindow, clientOrigin.x - rcWindow.left, clientOrigin.y - rcWindow.top,
		SRCCOPY);

end:
	if (oldWindowBitmap) SelectObject(hdcWindow, oldWindowBitmap);
	if (hWindowBitmap) DeleteObject(hWindowBitmap);
	if (hdcWindow) DeleteDC(hdcWindow);
	return result;
}

BOOL HdcCapture::CopyBitmapToTexture(
	const HBITMAP hBitmap,
	const HDC hdc,
	ID3D11Device* device,
	ID3D11DeviceContext* deviceCtx,
	ComPtr<ID3D11Texture2D>& textureBGRA
)
{
	if (!hBitmap || hBitmap == INVALID_HANDLE_VALUE ||
		!hdc || hdc == INVALID_HANDLE_VALUE ||
		!device ||
		!deviceCtx)
		return FALSE;

	BOOL result = FALSE;

	BITMAPINFOHEADER bi{ };
	DWORD dwBmpSize = 0;
	HRESULT hr{};
	BITMAP bitmap{};
	D3D11_MAPPED_SUBRESOURCE map{};

	//release
	void* pData{ nullptr };

	// hBitmap must NOT be selected into hdc here (GetDIBits requirement)

	result = GetObject(hBitmap, sizeof(BITMAP), &bitmap) == sizeof(BITMAP);
	if (!result)
		goto end;

	bi.biSize = sizeof(BITMAPINFOHEADER);
	bi.biWidth = bitmap.bmWidth;
	bi.biHeight = -bitmap.bmHeight;
	bi.biPlanes = 1;
	bi.biBitCount = 32;
	bi.biCompression = BI_RGB;
	bi.biSizeImage = 0;
	bi.biXPelsPerMeter = 0;
	bi.biYPelsPerMeter = 0;
	bi.biClrUsed = 0;
	bi.biClrImportant = 0;

	dwBmpSize = bitmap.bmWidth * 4 * bitmap.bmHeight;

	// Reuse buffer or allocate if needed
	if (_bufferSize < dwBmpSize)
	{
		if (_pBitmapBuffer)
			delete[] _pBitmapBuffer;
		_pBitmapBuffer = new BYTE[dwBmpSize];
		_bufferSize = dwBmpSize;
	}
	pData = _pBitmapBuffer;

	result = GetDIBits(hdc, hBitmap, 0,
		(UINT)bitmap.bmHeight,
		pData,
		(BITMAPINFO*)&bi,
		DIB_RGB_COLORS) == bitmap.bmHeight;
	if (!result)
		goto end;

	{
		D3D11_TEXTURE2D_DESC texDesc;
		ZeroMemory(&texDesc, sizeof(D3D11_TEXTURE2D_DESC));

		if (textureBGRA.Get())
			textureBGRA->GetDesc(&texDesc);

		if (texDesc.Width != bitmap.bmWidth ||
			texDesc.Height != bitmap.bmHeight ||
			(texDesc.BindFlags & D3D11_BIND_SHADER_RESOURCE) != D3D11_BIND_SHADER_RESOURCE ||
			texDesc.Usage != D3D11_USAGE_DYNAMIC ||
			texDesc.CPUAccessFlags != D3D11_CPU_ACCESS_WRITE)
		{
			//create new texture
			texDesc.Width = bitmap.bmWidth;
			texDesc.Height = bitmap.bmHeight;
			texDesc.MipLevels = 1;
			texDesc.ArraySize = 1;
			texDesc.Format = DXGI_FORMAT::DXGI_FORMAT_B8G8R8A8_UNORM;
			texDesc.SampleDesc.Count = 1;
			texDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;//0
			texDesc.Usage = D3D11_USAGE_DYNAMIC;// D3D11_USAGE_DEFAULT;
			texDesc.MiscFlags = 0;
			texDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
			hr = device->CreateTexture2D(&texDesc, NULL, textureBGRA.ReleaseAndGetAddressOf());
			result = SUCCEEDED(hr);
			if (!result)
				goto end;
		}
	}

	hr = deviceCtx->Map(textureBGRA.Get(), 0, D3D11_MAP::D3D11_MAP_WRITE_DISCARD, 0, &map);
	result = SUCCEEDED(hr);
	if (result)
	{
		UINT64 bitmapLineSize = 4 * bitmap.bmWidth;
		if (map.RowPitch == bitmapLineSize)
		{
			memcpy(map.pData, pData, map.DepthPitch);
		}
		else
		{
			UINT64 sizeCopy = min(bitmapLineSize, map.RowPitch);
			for (int i = 0; i < bitmap.bmHeight; i++)
			{
				memcpy(
					(void*)((UINT64)map.pData + (UINT64)(map.RowPitch * i)),
					(void*)((UINT64)pData + (UINT64)(bitmapLineSize * i)),
					sizeCopy
				);
			}
		}
		deviceCtx->Unmap(textureBGRA.Get(), 0);
	}

end:
	// Don't delete buffer - it's reused
	//if (pData)
	//	delete[] pData;
	return result;
}