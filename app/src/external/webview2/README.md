WebView2.h from the Microsoft.Web.WebView2 NuGet package 1.0.4258.31 (build/native/include), unchanged; LICENSE.txt
is that package's. EventToken.h is ours: the one type WebView2.h takes from the Windows SDK, which mingw-w64 lacks.
The loader it goes with, WebView2Loader.dll (build/native/x64), is shipped in app/res/webview/.
