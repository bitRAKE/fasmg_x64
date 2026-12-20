; expect: symbol 'window.hieght' is undefined or out of scope
namespace window
	width = 640
	height = 480
end namespace
dw window.width, window.hieght
