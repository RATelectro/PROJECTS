{ Altium 24.2 Script - Documented API Usage }
{ References: }
{ 1. ISch_Component Interface - Altium API Documentation }
{ 2. ISch_Lib Methods - Altium Scripting Guide }
procedure UpdateComponent;
var
    SchLib       : ISch_Lib;
    Component    : ISch_Component;
    NewPart      : ISch_Component;
    R            : ISch_Rectangle;
    TextObj      : ISch_TextFrame;
    Pin         : ISch_Pin;
    i           : Integer;
begin
    // Get current schematic library (Documented method)
    SchLib := SchServer.GetCurrentSchDocument;
    if SchLib = nil then
    begin
        ShowMessage('Please open a schematic library first');
        Exit;
    end;

    // If Component_1 not found, use first component
    if Component = nil then
    begin
        if SchLib.GetPrimitiveCount('Component') > 0 then
            Component := SchLib.GetPrimitiveAt('Component', 0)
        else
        begin
            ShowMessage('No components found in this library');
            Exit;
        end;
    end;
    
// OR //

    // Create a library component (a page of the library is created).
    Component := SchServer.SchObjectFactory(eSchComponent, eCreate_Default);
    If Component = Nil Then Exit;


    // Set up parameters for the library component.
    Component.CurrentPartID := 1;
    Component.DisplayMode   := 0;

    // Define the LibReference and add the component to the library.
    Component.LibReference := 'Custom';
    

    // Initialize component as multi-part (Documented methods)
    Component.ComponentDescription := 'MCU with 144 pins' + #13#10 + 'Grouped by function';
    Component.Designator.Text      := 'U?';
    Component.LibReference := 'MCU_Pinout';
    //Component.IsMultiPart := True;
    Component.PartCount := 17;

    // Part 1: QUADSPI
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('1');
    NewPart.LibReference := 'QUADSPI';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '1' + ': ' + 'QUADSPI';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE2';
    Pin.Name := 'QUADSPI_BK1_IO2';
    Pin.OwnerPartId := 1;
    Pin.Location := Point(100, 100);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF10';
    Pin.Name := 'QUADSPI_CLK';
    Pin.OwnerPartId := 1;
    Pin.Location := Point(200, 100);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD11';
    Pin.Name := 'QUADSPI_BK1_IO0';
    Pin.OwnerPartId := 1;
    Pin.Location := Point(300, 100);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD12';
    Pin.Name := 'QUADSPI_BK1_IO1';
    Pin.OwnerPartId := 1;
    Pin.Location := Point(400, 100);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD13';
    Pin.Name := 'QUADSPI_BK1_IO3';
    Pin.OwnerPartId := 1;
    Pin.Location := Point(500, 100);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG6';
    Pin.Name := 'QUADSPI_BK1_NCS';
    Pin.OwnerPartId := 1;
    Pin.Location := Point(600, 100);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 2: UNGROUPED
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('2');
    NewPart.LibReference := 'UNGROUPED';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '2' + ': ' + 'UNGROUPED';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE3';
    Pin.Name := 'PE3';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(100, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE4';
    Pin.Name := 'PE4';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(200, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC14-OSC32_IN (OSC32_IN)';
    Pin.Name := 'PC14-OSC32_IN (OSC32_IN)';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(300, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC15-OSC32_OUT (OSC32_OUT)';
    Pin.Name := 'PC15-OSC32_OUT (OSC32_OUT)';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(400, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'NRST';
    Pin.Name := 'NRST';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(500, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VREF+';
    Pin.Name := 'VREF+';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(600, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB12';
    Pin.Name := 'PB12';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(700, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB13';
    Pin.Name := 'PB13';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(800, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG2';
    Pin.Name := 'PG2';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(900, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG3';
    Pin.Name := 'PG3';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(1000, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG7';
    Pin.Name := 'PG7';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(1100, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA8';
    Pin.Name := 'PA8';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(1200, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA9';
    Pin.Name := 'PA9';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(1300, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA15 (JTDI)';
    Pin.Name := 'PA15 (JTDI)';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(1400, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD3';
    Pin.Name := 'PD3';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(1500, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG13';
    Pin.Name := 'PG13';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(1600, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG14';
    Pin.Name := 'PG14';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(1700, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB3 (JTDO/TRACESWO)';
    Pin.Name := 'PB3 (JTDO/TRACESWO)';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(1800, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB4 (NJTRST)';
    Pin.Name := 'PB4 (NJTRST)';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(1900, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB5';
    Pin.Name := 'PB5';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(2000, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB6';
    Pin.Name := 'PB6';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(2100, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB7';
    Pin.Name := 'PB7';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(2200, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'BOOT0';
    Pin.Name := 'BOOT0';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(2300, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB8';
    Pin.Name := 'PB8';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(2400, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PDR_ON';
    Pin.Name := 'PDR_ON';
    Pin.OwnerPartId := 2;
    Pin.Location := Point(2500, 200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 3: FMC
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('3');
    NewPart.LibReference := 'FMC';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '3' + ': ' + 'FMC';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE5';
    Pin.Name := 'FMC_A21';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(100, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE6';
    Pin.Name := 'FMC_A22';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(200, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF0';
    Pin.Name := 'FMC_A0';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(300, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF1';
    Pin.Name := 'FMC_A1';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(400, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF2';
    Pin.Name := 'FMC_A2';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(500, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF3';
    Pin.Name := 'FMC_A3';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(600, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF4';
    Pin.Name := 'FMC_A4';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(700, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF5';
    Pin.Name := 'FMC_A5';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(800, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC0';
    Pin.Name := 'FMC_SDNWE';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(900, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC2_C';
    Pin.Name := 'FMC_SDNE0';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(1000, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC3_C';
    Pin.Name := 'FMC_SDCKE0';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(1100, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF11';
    Pin.Name := 'FMC_SDNRAS';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(1200, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF12';
    Pin.Name := 'FMC_A6';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(1300, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF13';
    Pin.Name := 'FMC_A7';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(1400, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF14';
    Pin.Name := 'FMC_A8';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(1500, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF15';
    Pin.Name := 'FMC_A9';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(1600, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG0';
    Pin.Name := 'FMC_A10';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(1700, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG1';
    Pin.Name := 'FMC_A11';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(1800, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE7';
    Pin.Name := 'FMC_D4';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(1900, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE8';
    Pin.Name := 'FMC_D5';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(2000, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE9';
    Pin.Name := 'FMC_D6';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(2100, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE10';
    Pin.Name := 'FMC_D7';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(2200, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE11';
    Pin.Name := 'FMC_D8';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(2300, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE12';
    Pin.Name := 'FMC_D9';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(2400, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE13';
    Pin.Name := 'FMC_D10';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(2500, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE14';
    Pin.Name := 'FMC_D11';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(2600, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE15';
    Pin.Name := 'FMC_D12';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(2700, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD8';
    Pin.Name := 'FMC_D13';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(2800, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD9';
    Pin.Name := 'FMC_D14';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(2900, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD10';
    Pin.Name := 'FMC_D15';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(3000, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD14';
    Pin.Name := 'FMC_D0';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(3100, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD15';
    Pin.Name := 'FMC_D1';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(3200, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG4';
    Pin.Name := 'FMC_BA0';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(3300, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG5';
    Pin.Name := 'FMC_BA1';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(3400, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG8';
    Pin.Name := 'FMC_SDCLK';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(3500, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC7';
    Pin.Name := 'FMC_NE1';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(3600, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD0';
    Pin.Name := 'FMC_D2';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(3700, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD1';
    Pin.Name := 'FMC_D3';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(3800, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD4';
    Pin.Name := 'FMC_NOE';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(3900, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD5';
    Pin.Name := 'FMC_NWE';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(4000, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG12';
    Pin.Name := 'FMC_NE4';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(4100, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG15';
    Pin.Name := 'FMC_SDNCAS';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(4200, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE0';
    Pin.Name := 'FMC_NBL0';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(4300, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PE1';
    Pin.Name := 'FMC_NBL1';
    Pin.OwnerPartId := 3;
    Pin.Location := Point(4400, 300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 4: POWER
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('4');
    NewPart.LibReference := 'POWER';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '4' + ': ' + 'POWER';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VBAT';
    Pin.Name := 'VBAT';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(100, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VSS';
    Pin.Name := 'VSS';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(200, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VDD';
    Pin.Name := 'VDD';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(300, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VDD';
    Pin.Name := 'VDD';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(400, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VSSA';
    Pin.Name := 'VSSA';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(500, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VDDA';
    Pin.Name := 'VDDA';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(600, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VSS';
    Pin.Name := 'VSS';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(700, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VDD';
    Pin.Name := 'VDD';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(800, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VSS';
    Pin.Name := 'VSS';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(900, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VDD';
    Pin.Name := 'VDD';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(1000, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VSS';
    Pin.Name := 'VSS';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(1100, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VDD';
    Pin.Name := 'VDD';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(1200, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VCAP';
    Pin.Name := 'VCAP';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(1300, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VDD';
    Pin.Name := 'VDD';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(1400, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VSS';
    Pin.Name := 'VSS';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(1500, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VDD';
    Pin.Name := 'VDD';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(1600, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VSS';
    Pin.Name := 'VSS';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(1700, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VDD33_USB';
    Pin.Name := 'VDD33_USB';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(1800, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VCAP';
    Pin.Name := 'VCAP';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(1900, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VSS';
    Pin.Name := 'VSS';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(2000, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VDD';
    Pin.Name := 'VDD';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(2100, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VSS';
    Pin.Name := 'VSS';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(2200, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VDD';
    Pin.Name := 'VDD';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(2300, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VSS';
    Pin.Name := 'VSS';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(2400, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VDD';
    Pin.Name := 'VDD';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(2500, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'VDD';
    Pin.Name := 'VDD';
    Pin.OwnerPartId := 4;
    Pin.Location := Point(2600, 400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 5: GPIO
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('5');
    NewPart.LibReference := 'GPIO';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '5' + ': ' + 'GPIO';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC13';
    Pin.Name := 'GPIO_Output';
    Pin.OwnerPartId := 5;
    Pin.Location := Point(100, 500);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB2';
    Pin.Name := 'GPIO_Output';
    Pin.OwnerPartId := 5;
    Pin.Location := Point(200, 500);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC6';
    Pin.Name := 'GPIO_Output';
    Pin.OwnerPartId := 5;
    Pin.Location := Point(300, 500);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA10';
    Pin.Name := 'GPIO_Input';
    Pin.OwnerPartId := 5;
    Pin.Location := Point(400, 500);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 6: SPI5
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('6');
    NewPart.LibReference := 'SPI5';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '6' + ': ' + 'SPI5';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF6';
    Pin.Name := 'SPI5_NSS';
    Pin.OwnerPartId := 6;
    Pin.Location := Point(100, 600);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF7';
    Pin.Name := 'SPI5_SCK';
    Pin.OwnerPartId := 6;
    Pin.Location := Point(200, 600);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF8';
    Pin.Name := 'SPI5_MISO';
    Pin.OwnerPartId := 6;
    Pin.Location := Point(300, 600);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PF9';
    Pin.Name := 'SPI5_MOSI';
    Pin.OwnerPartId := 6;
    Pin.Location := Point(400, 600);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 7: RCC
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('7');
    NewPart.LibReference := 'RCC';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '7' + ': ' + 'RCC';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PH0-OSC_IN (PH0)';
    Pin.Name := 'RCC_OSC_IN';
    Pin.OwnerPartId := 7;
    Pin.Location := Point(100, 700);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PH1-OSC_OUT (PH1)';
    Pin.Name := 'RCC_OSC_OUT';
    Pin.OwnerPartId := 7;
    Pin.Location := Point(200, 700);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 8: ADC1
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('8');
    NewPart.LibReference := 'ADC1';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '8' + ': ' + 'ADC1';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC1';
    Pin.Name := 'ADC1_INP11';
    Pin.OwnerPartId := 8;
    Pin.Location := Point(100, 800);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA3';
    Pin.Name := 'ADC1_INP15';
    Pin.OwnerPartId := 8;
    Pin.Location := Point(200, 800);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA4';
    Pin.Name := 'ADC1_INP18';
    Pin.OwnerPartId := 8;
    Pin.Location := Point(300, 800);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA5';
    Pin.Name := 'ADC1_INP19';
    Pin.OwnerPartId := 8;
    Pin.Location := Point(400, 800);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA6';
    Pin.Name := 'ADC1_INP3';
    Pin.OwnerPartId := 8;
    Pin.Location := Point(500, 800);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA7';
    Pin.Name := 'ADC1_INP7';
    Pin.OwnerPartId := 8;
    Pin.Location := Point(600, 800);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC4';
    Pin.Name := 'ADC1_INP4';
    Pin.OwnerPartId := 8;
    Pin.Location := Point(700, 800);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC5';
    Pin.Name := 'ADC1_INP8';
    Pin.OwnerPartId := 8;
    Pin.Location := Point(800, 800);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB0';
    Pin.Name := 'ADC1_INP9';
    Pin.OwnerPartId := 8;
    Pin.Location := Point(900, 800);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB1';
    Pin.Name := 'ADC1_INP5';
    Pin.OwnerPartId := 8;
    Pin.Location := Point(1000, 800);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 9: UART4
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('9');
    NewPart.LibReference := 'UART4';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '9' + ': ' + 'UART4';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA0';
    Pin.Name := 'UART4_TX';
    Pin.OwnerPartId := 9;
    Pin.Location := Point(100, 900);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA1';
    Pin.Name := 'UART4_RX';
    Pin.OwnerPartId := 9;
    Pin.Location := Point(200, 900);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 10: USART2
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('10');
    NewPart.LibReference := 'USART2';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '10' + ': ' + 'USART2';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA2';
    Pin.Name := 'USART2_TX';
    Pin.OwnerPartId := 10;
    Pin.Location := Point(100, 1000);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD6';
    Pin.Name := 'USART2_RX';
    Pin.OwnerPartId := 10;
    Pin.Location := Point(200, 1000);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 11: I2C2
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('11');
    NewPart.LibReference := 'I2C2';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '11' + ': ' + 'I2C2';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB10';
    Pin.Name := 'I2C2_SCL';
    Pin.OwnerPartId := 11;
    Pin.Location := Point(100, 1100);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB11';
    Pin.Name := 'I2C2_SDA';
    Pin.OwnerPartId := 11;
    Pin.Location := Point(200, 1100);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 12: SPI2
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('12');
    NewPart.LibReference := 'SPI2';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '12' + ': ' + 'SPI2';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB14';
    Pin.Name := 'SPI2_MISO';
    Pin.OwnerPartId := 12;
    Pin.Location := Point(100, 1200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB15';
    Pin.Name := 'SPI2_MOSI';
    Pin.OwnerPartId := 12;
    Pin.Location := Point(200, 1200);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 13: SDMMC1
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('13');
    NewPart.LibReference := 'SDMMC1';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '13' + ': ' + 'SDMMC1';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC8';
    Pin.Name := 'SDMMC1_D0';
    Pin.OwnerPartId := 13;
    Pin.Location := Point(100, 1300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC9';
    Pin.Name := 'SDMMC1_D1';
    Pin.OwnerPartId := 13;
    Pin.Location := Point(200, 1300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC10';
    Pin.Name := 'SDMMC1_D2';
    Pin.OwnerPartId := 13;
    Pin.Location := Point(300, 1300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC11';
    Pin.Name := 'SDMMC1_D3';
    Pin.OwnerPartId := 13;
    Pin.Location := Point(400, 1300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PC12';
    Pin.Name := 'SDMMC1_CK';
    Pin.OwnerPartId := 13;
    Pin.Location := Point(500, 1300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD2';
    Pin.Name := 'SDMMC1_CMD';
    Pin.OwnerPartId := 13;
    Pin.Location := Point(600, 1300);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 14: USB
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('14');
    NewPart.LibReference := 'USB';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '14' + ': ' + 'USB';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA11';
    Pin.Name := 'USB_OTG_FS_DM';
    Pin.OwnerPartId := 14;
    Pin.Location := Point(100, 1400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA12';
    Pin.Name := 'USB_OTG_FS_DP';
    Pin.OwnerPartId := 14;
    Pin.Location := Point(200, 1400);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 15: DEBUG
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('15');
    NewPart.LibReference := 'DEBUG';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '15' + ': ' + 'DEBUG';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA13 (JTMS/SWDIO)';
    Pin.Name := 'DEBUG_JTMS-SWDIO';
    Pin.OwnerPartId := 15;
    Pin.Location := Point(100, 1500);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PA14 (JTCK/SWCLK)';
    Pin.Name := 'DEBUG_JTCK-SWCLK';
    Pin.OwnerPartId := 15;
    Pin.Location := Point(200, 1500);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 16: SPI1
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('16');
    NewPart.LibReference := 'SPI1';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '16' + ': ' + 'SPI1';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PD7';
    Pin.Name := 'SPI1_MOSI';
    Pin.OwnerPartId := 16;
    Pin.Location := Point(100, 1600);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG9';
    Pin.Name := 'SPI1_MISO';
    Pin.OwnerPartId := 16;
    Pin.Location := Point(200, 1600);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG10';
    Pin.Name := 'SPI1_NSS';
    Pin.OwnerPartId := 16;
    Pin.Location := Point(300, 1600);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PG11';
    Pin.Name := 'SPI1_SCK';
    Pin.OwnerPartId := 16;
    Pin.Location := Point(400, 1600);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    // Part 17: I2C4
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('17');
    NewPart.LibReference := 'I2C4';
    // Create a rectangle object for the new part.
    R := SchServer.SchObjectFactory(eRectangle, eCreate_Default);
    If R = Nil Then Exit;
    // Define the rectangle parameters.
    R.LineWidth := eSmall;
    R.Location  := Point(MilsToCoord(390), MilsToCoord(90));
    R.Corner    := Point(MilsToCoord(790), MilsToCoord(860));
    R.Color     := $800000;    // YELLOW
    R.AreaColor := $FFFFB0;    // BLACK
    R.IsSolid   := True;
    R.OwnerPartId          := SchLib.CurrentSchComponent.CurrentPartID;
    R.OwnerPartDisplayMode := SchLib.CurrentSchComponent.DisplayMode;

        // Create text object
    TextObj := SchServer.SchObjectFactory(eTextFrame, eCreate_Default);
    TextObj.Text := 'part ' + '17' + ': ' + 'I2C4';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := 'PB9';
    Pin.Name := 'I2C4_SDA';
    Pin.OwnerPartId := 17;
    Pin.Location := Point(100, 1700);
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);

    // Add the new part to component
    Component.AddSchObject(NewPart);

    
    SchLib.AddSchComponent(Component);
    // Send a system notification that a new component has been added to the library.
    SchServer.RobotManager.SendMessage(nil, c_BroadCast, SCHM_PrimitiveRegistration, Component.I_ObjectAddress);
    SchLib.CurrentSchComponent := Component;
    // Refresh library.
    SchLib.GraphicallyInvalidate;
    
    // Finalize changes (Documented methods)
    //SchLib.GraphicallyInvalidate;
    //SchLib.RegisterInternalStateChange;
    //SchLib.SetState_DocumentDirty(True);
    
    ShowMessage('Successfully updated component with 17 functional groups');
end;
