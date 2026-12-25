import csv
import os
from collections import defaultdict

def parse_pinout_csv(csv_file):
    """Parse CubeMX-generated CSV pinout file with columns: Position,Name,Type,Signal"""
    pin_groups = defaultdict(list)
    total_pins = 0

    with open(csv_file, 'r', encoding='utf-8') as f:
        reader = csv.DictReader(f)
        for row in reader:
            total_pins += 1
            pin_name = row['Name'].strip()
            signal = row['Signal'].strip()
            pin_type = row['Type'].strip().upper()
            
            # Group power/ground pins
            if pin_type in ['POWER', 'VDD', 'VCC']:
                pin_groups['POWER'].append((pin_name, signal))
                continue
            elif pin_type in ['GND', 'VSS']:
                pin_groups['GROUND'].append((pin_name, signal))
                continue
                
            # Group by first part of signal name (before underscore)
            if signal and '_' in signal:
                group = signal.split('_')[0]
                pin_groups[group].append((pin_name, signal))
            else:
                pin_groups['UNGROUPED'].append((pin_name, signal))
    
    return pin_groups, total_pins

def generate_altium_script(pin_groups, total_pins, output_script="UpdateComponent.pas"):
    """Generate Altium 24.2 script using documented API calls"""
    with open(output_script, 'w', encoding='utf-8') as f:
        # Header with documentation references
        header = """\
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
    Component.ComponentDescription := 'MCU with %d pins' + #13#10 + 'Grouped by function';
    Component.Designator.Text      := 'U?';
    Component.LibReference := 'MCU_Pinout';
    //Component.IsMultiPart := True;
    Component.PartCount := %d;
""" % (total_pins, len(pin_groups))
        f.write(header)

        # Create parts for each functional group
        for part_idx, (group_name, pins) in enumerate(pin_groups.items(), 1):
            part_header = """
    // Part {part_idx}: {group_name}
    NewPart := SchServer.SchObjectFactory(eSchComponent, eCreate_Default); // eComponent
    NewPart.PartIdString('{part_idx}');
    NewPart.LibReference := '{group_name}';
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
    TextObj.Text := 'part ' + '{part_idx}' + ': ' + '{group_name}';  // Set text content
    TextObj.Location := Point(100, 100);  // Position (mil units)
    //TextObj.FontID := 'Courier New';  // Font (optional)
    //TextObj.Size := 10;  // Font size (points)
    // Add to component
    NewPart.AddSchObject(TextObj);

    // Add pins to this part
""".format(part_idx=part_idx, group_name=group_name)
            f.write(part_header)

            for pin_num, (pin_name, signal) in enumerate(pins, 1):
                display_name = signal if signal else pin_name
                pin_code = """\
    Pin := SchServer.SchObjectFactory(ePin, eCreate_Default);
    Pin.Designator := '{designator}';
    Pin.Name := '{name}';
    Pin.OwnerPartId := {owner};
    Pin.Location := Point({x}, {y});
    Pin.Orientation := eRotate0;
    Pin.ShowName := True;
    Pin.ShowDesignator := True;
    NewPart.AddSchObject(Pin);
""".format(
                    designator=pin_name,
                    name=display_name,
                    owner=part_idx,
                    x=pin_num * 100,
                    y=part_idx * 100
                )
                f.write(pin_code)

            f.write("""
    // Add the new part to component
    Component.AddSchObject(NewPart);
""")

        # Finalize document
        footer = """
    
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
    
    ShowMessage('Successfully updated component with {group_count} functional groups');
end;
""".format(group_count=len(pin_groups))
        f.write(footer)

if __name__ == "__main__":
    csv_file = "pinout.csv"  # Expected columns: Position,Name,Type,Signal
    output_script = "UpdateComponent.pas"
    
    if not os.path.exists(csv_file):
        print(f"Error: File '{csv_file}' not found!")
        print("Expected CSV format: Position,Name,Type,Signal")
    else:
        pin_groups, total_pins = parse_pinout_csv(csv_file)
        print(f"Found {total_pins} pins in {len(pin_groups)} groups:")
        for group, pins in sorted(pin_groups.items()):
            print(f"  {group}: {len(pins)} pins")
        
        generate_altium_script(pin_groups, total_pins, output_script)
        print(f"\nGenerated Altium script: '{output_script}'")
        print("Instructions:")
        print("1. Open your schematic library (.SchLib) in Altium 24.2")
        print("2. Select 'Component_1'")
        print("3. Run the script from DXP → Run Script")
