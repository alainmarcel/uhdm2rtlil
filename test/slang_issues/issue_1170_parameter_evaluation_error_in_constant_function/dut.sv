// MikePopoloski/slang#1170 (closed): Parameter evaluation error in constant function with array access
// https://github.com/MikePopoloski/slang/issues/1170
// Code block(s) from the issue; harvested by test/slang_issues/harvest.py

// ---- b0.sv
    module Test (__o_data);

      typedef struct packed {
        int width;
      } t_config;

      parameter t_config Config[2] = '{
        0: '{ width: 4 },
        1: '{ width: 8 }
      };

      function automatic int get_max_size(t_config conf[2]);
        int _max = -1;
        for (int i = 0; i < 2; i++) begin
          if (conf[i].width > _max) begin
            _max = conf[i].width;
          end
        end
        return _max;
      endfunction

      parameter int Width = get_max_size(Config);

      logic [Width-1:0] data;
      assign data[0 +: Width] = 0;

      initial begin
        $display("Width: %0d", Width);
        $display("Data: %0h", data);
        $finish();
      end

    
  // controllable/observable ports added by test/yosys_issues/observe.py
  output logic __o_data;
  assign __o_data = data;
endmodule

