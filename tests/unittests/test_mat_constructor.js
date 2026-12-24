import { tests, eq } from './tinytest.js';
import * as cv from 'opencv';

// Mat(size, type): type constants differ between OpenCV 4 and 5 (CV_8UC3 is 16
// or 64), so only the exported constants are portable.

const shape = m => [m.rows, m.cols, m.channels(), m.depth(), m.type()].join(',');

tests({
  'new Mat(Size, type) takes the type'() {
    eq(shape(new cv.Mat(new cv.Size(7, 5), cv.CV_8UC3)), `5,7,3,${cv.CV_8U},${cv.CV_8UC3}`);
    eq(shape(new cv.Mat(new cv.Size(7, 5), cv.CV_32FC2)), `5,7,2,${cv.CV_32F},${cv.CV_32FC2}`);
  },
  'new Mat([w, h], type) and new Mat(rows, cols, type)'() {
    eq(shape(new cv.Mat([7, 5], cv.CV_8UC3)), `7,5,3,${cv.CV_8U},${cv.CV_8UC3}`);
    eq(shape(new cv.Mat(5, 7, cv.CV_8UC3)), `5,7,3,${cv.CV_8U},${cv.CV_8UC3}`);
  },
});
