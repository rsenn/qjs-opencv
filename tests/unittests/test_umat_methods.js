import { tests, eq } from './tinytest.js';
import * as cv from 'opencv';

// UMat.empty()/isContinuous() are methods, as on Mat and in opencv.js

tests({
  'UMat.empty() and isContinuous() are methods'() {
    const m = new cv.UMat(3, 3, cv.CV_8UC1);
    eq(typeof m.empty, 'function');
    eq(m.empty(), false);
    eq(m.isContinuous(), true);
    eq(new cv.UMat().empty(), true);
  },
});
