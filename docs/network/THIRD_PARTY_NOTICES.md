# Third-party notices

## Tesla Model 3/Y CAN signal layout reference

`battery_monitor_pure.h` contains a small, independently implemented decoder for selected Tesla CAN signals. Signal names, IDs, bit positions, and scale factors were cross-checked against the community `Model3CAN.dbc` from Josh Wardell's [`joshwardell/model3dbc`](https://github.com/joshwardell/model3dbc), commit `c56c113c353d09b1a5dd57677461f02fe8b7c6ca` (MIT License). The DBC itself is not bundled. The supplied `can_capture/` frames were used as an additional empirical cross-check. The mappings remain vehicle/firmware dependent and are not an official Tesla specification.

MIT License

Copyright (c) 2019 Josh Wardell

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
