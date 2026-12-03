function isDark(color) {

  var r = color.r;
  var g = color.g;
  var b = color.b;

  // Using the HSP value, determine whether the color is light or dark
  // 根据 HSP 亮度值判断颜色偏亮还是偏暗。
  var colorArray = [r, g , b ].map(v => {
    if (v <= 0.03928) {
      return v / 12.92
    }

    return Math.pow((v + 0.055) / 1.055, 2.4)
  })

  var luminance = 0.2126 * colorArray[0] + 0.7152 * colorArray[1] + 0.0722 * colorArray[2]

  return luminance <= 0.179
}